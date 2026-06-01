/*
 * rc_pingpong_mlx5 - RC pingpong over mlx5 NIC with driver-mediated doorbell.
 *
 * Based on rdma-core rc_pingpong example. The send path is replaced:
 * instead of ibv_post_send, we extract the SQ/UAR/dbrec physical pages,
 * send them to a kernel driver, and the driver writes the WQE into the SQ
 * and rings the doorbell through its own vmalloc/ioremap mappings.
 *
 * Requires: mlx5 NIC, elmnt_ctl kernel module loaded.
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <unistd.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <sys/time.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <malloc.h>
#include <endian.h>

#include <infiniband/verbs.h>
#include <infiniband/mlx5dv.h>

/*
 * ELC ioctl definitions from the elmnt-ctl driver UAPI header.
 * Copy element_ctl.h from elmnt-ctl/include/uapi/misc/ into this directory.
 */
#include "element_ctl.h"

/* mlx5 opcodes */
#define MLX5_OPCODE_SEND 0x0a
#define MLX5_WQE_CTRL_CQ_UPDATE (1 << 2)

enum {
	PINGPONG_RECV_WRID = 1,
	PINGPONG_SEND_WRID = 2,
};

/* [SAGIV: from original rc_pingpong.c - simplified: removed ODP, DM, timestamps,
 * comp_channel, new_send API, mtu option, events, inline flags.
 * Added: mlx5dv QP introspection fields, driver fd, SQ producer index.] */
struct pingpong_dest {
	int lid;
	int qpn;
	int psn;
	union ibv_gid gid;
};

struct pingpong_context {
	struct ibv_context *context;
	struct ibv_pd *pd;
	struct ibv_mr *mr;
	struct ibv_cq *cq;
	struct ibv_qp *qp;
	char *buf;
	int size;
	int rx_depth;
	int pending;

	/* mlx5 direct verbs info */
	struct mlx5dv_qp dv_qp;
	uint32_t qp_num;

	/* driver fd */
	int drv_fd;

	/* SQ producer index tracked in userspace for WQE building */
	uint32_t sq_cur_post;
};

/* [SAGIV: from original rc_pingpong.c - GID helpers inlined here instead of
 * using pingpong.h shared helpers (gid_to_wire_gid / wire_gid_to_gid)] */

static void gid_to_wire(const union ibv_gid *gid, char *wgid)
{
	for (int i = 0; i < 16; i++)
		sprintf(wgid + i * 2, "%02x", gid->raw[i]);
}

static void wire_to_gid(const char *wgid, union ibv_gid *gid)
{
	for (int i = 0; i < 16; i++) {
		char tmp[3] = { wgid[i * 2], wgid[i * 2 + 1], 0 };
		gid->raw[i] = (uint8_t)strtol(tmp, NULL, 16);
	}
}

/* [SAGIV: from original rc_pingpong.c - pp_connect_ctx simplified:
 * removed mtu parameter (hardcoded IBV_MTU_1024)] */

static int pp_connect_ctx(struct pingpong_context *ctx, int port, int my_psn,
			  int sl, struct pingpong_dest *dest, int sgid_idx)
{
	struct ibv_qp_attr attr = {
		.qp_state        = IBV_QPS_RTR,
		.path_mtu        = IBV_MTU_1024,
		.dest_qp_num     = dest->qpn,
		.rq_psn          = dest->psn,
		.max_dest_rd_atomic = 1,
		.min_rnr_timer   = 12,
		.ah_attr         = {
			.is_global  = 0,
			.dlid       = dest->lid,
			.sl         = sl,
			.src_path_bits = 0,
			.port_num   = port,
		},
	};

	if (dest->gid.global.interface_id) {
		attr.ah_attr.is_global = 1;
		attr.ah_attr.grh.hop_limit = 1;
		attr.ah_attr.grh.dgid = dest->gid;
		attr.ah_attr.grh.sgid_index = sgid_idx;
	}

	if (ibv_modify_qp(ctx->qp, &attr,
			  IBV_QP_STATE | IBV_QP_AV | IBV_QP_PATH_MTU |
				  IBV_QP_DEST_QPN | IBV_QP_RQ_PSN |
				  IBV_QP_MAX_DEST_RD_ATOMIC |
				  IBV_QP_MIN_RNR_TIMER)) {
		fprintf(stderr, "Failed to modify QP to RTR\n");
		return 1;
	}

	attr.qp_state = IBV_QPS_RTS;
	attr.timeout = 14;
	attr.retry_cnt = 7;
	attr.rnr_retry = 7;
	attr.sq_psn = my_psn;
	attr.max_rd_atomic = 1;

	if (ibv_modify_qp(ctx->qp, &attr,
			  IBV_QP_STATE | IBV_QP_TIMEOUT | IBV_QP_RETRY_CNT |
				  IBV_QP_RNR_RETRY | IBV_QP_SQ_PSN |
				  IBV_QP_MAX_QP_RD_ATOMIC)) {
		fprintf(stderr, "Failed to modify QP to RTS\n");
		return 1;
	}

	return 0;
}

/* [SAGIV: from original rc_pingpong.c - TCP exchange unchanged] */

static struct pingpong_dest *
pp_client_exch_dest(const char *servername, int port,
		    const struct pingpong_dest *my_dest)
{
	struct addrinfo *res, *t;
	struct addrinfo hints = { .ai_family = AF_UNSPEC,
				  .ai_socktype = SOCK_STREAM };
	char *service;
	char msg[sizeof "0000:000000:000000:00000000000000000000000000000000"];
	int n, sockfd = -1;
	struct pingpong_dest *rem_dest = NULL;
	char gid[33];

	if (asprintf(&service, "%d", port) < 0)
		return NULL;

	n = getaddrinfo(servername, service, &hints, &res);
	free(service);
	if (n < 0) {
		fprintf(stderr, "%s for %s:%d\n", gai_strerror(n), servername,
			port);
		return NULL;
	}

	for (t = res; t; t = t->ai_next) {
		sockfd = socket(t->ai_family, t->ai_socktype, t->ai_protocol);
		if (sockfd >= 0) {
			if (!connect(sockfd, t->ai_addr, t->ai_addrlen))
				break;
			close(sockfd);
			sockfd = -1;
		}
	}
	freeaddrinfo(res);

	if (sockfd < 0) {
		fprintf(stderr, "Couldn't connect to %s:%d\n", servername,
			port);
		return NULL;
	}

	gid_to_wire(&my_dest->gid, gid);
	sprintf(msg, "%04x:%06x:%06x:%s", my_dest->lid, my_dest->qpn,
		my_dest->psn, gid);

	if (write(sockfd, msg, sizeof msg) != sizeof msg) {
		fprintf(stderr, "Couldn't send local address\n");
		goto out;
	}

	if (read(sockfd, msg, sizeof msg) != sizeof msg ||
	    write(sockfd, "done", sizeof "done") != sizeof "done") {
		fprintf(stderr, "Couldn't read/write remote address\n");
		goto out;
	}

	rem_dest = malloc(sizeof(*rem_dest));
	if (!rem_dest)
		goto out;

	sscanf(msg, "%x:%x:%x:%s", &rem_dest->lid, &rem_dest->qpn,
	       &rem_dest->psn, gid);
	wire_to_gid(gid, &rem_dest->gid);

out:
	close(sockfd);
	return rem_dest;
}

static struct pingpong_dest *
pp_server_exch_dest(struct pingpong_context *ctx, int ib_port, int port, int sl,
		    const struct pingpong_dest *my_dest, int sgid_idx)
{
	struct addrinfo *res, *t;
	struct addrinfo hints = { .ai_flags = AI_PASSIVE,
				  .ai_family = AF_UNSPEC,
				  .ai_socktype = SOCK_STREAM };
	char *service;
	char msg[sizeof "0000:000000:000000:00000000000000000000000000000000"];
	int n, sockfd = -1, connfd;
	struct pingpong_dest *rem_dest = NULL;
	char gid[33];

	if (asprintf(&service, "%d", port) < 0)
		return NULL;

	n = getaddrinfo(NULL, service, &hints, &res);
	free(service);
	if (n < 0)
		return NULL;

	for (t = res; t; t = t->ai_next) {
		sockfd = socket(t->ai_family, t->ai_socktype, t->ai_protocol);
		if (sockfd >= 0) {
			n = 1;
			setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &n,
				   sizeof n);
			if (!bind(sockfd, t->ai_addr, t->ai_addrlen))
				break;
			close(sockfd);
			sockfd = -1;
		}
	}
	freeaddrinfo(res);

	if (sockfd < 0)
		return NULL;

	listen(sockfd, 1);
	connfd = accept(sockfd, NULL, NULL);
	close(sockfd);
	if (connfd < 0)
		return NULL;

	if (read(connfd, msg, sizeof msg) != sizeof msg) {
		close(connfd);
		return NULL;
	}

	rem_dest = malloc(sizeof(*rem_dest));
	if (!rem_dest) {
		close(connfd);
		return NULL;
	}

	sscanf(msg, "%x:%x:%x:%s", &rem_dest->lid, &rem_dest->qpn,
	       &rem_dest->psn, gid);
	wire_to_gid(gid, &rem_dest->gid);

	if (pp_connect_ctx(ctx, ib_port, my_dest->psn, sl, rem_dest,
			   sgid_idx)) {
		free(rem_dest);
		rem_dest = NULL;
		goto out;
	}

	gid_to_wire(&my_dest->gid, gid);
	sprintf(msg, "%04x:%06x:%06x:%s", my_dest->lid, my_dest->qpn,
		my_dest->psn, gid);

	if (write(connfd, msg, sizeof msg) != sizeof msg ||
	    read(connfd, msg, sizeof msg) != sizeof "done") {
		free(rem_dest);
		rem_dest = NULL;
	}

out:
	close(connfd);
	return rem_dest;
}

/* [SAGIV: from original rc_pingpong.c - pp_post_recv simplified:
 * removed use_dm flag] */

static int pp_post_recv(struct pingpong_context *ctx, int n)
{
	struct ibv_sge list = {
		.addr = (uintptr_t)ctx->buf,
		.length = ctx->size,
		.lkey = ctx->mr->lkey,
	};
	struct ibv_recv_wr wr = {
		.wr_id = PINGPONG_RECV_WRID,
		.sg_list = &list,
		.num_sge = 1,
	};
	struct ibv_recv_wr *bad_wr;
	int i;

	for (i = 0; i < n; ++i)
		if (ibv_post_recv(ctx->qp, &wr, &bad_wr))
			break;
	return i;
}

/* [SAGIV: NEW - replaces pp_post_send from original rc_pingpong.c.
 * Instead of ibv_post_send, builds a raw mlx5 WQE and sends it
 * to the kernel driver via ioctl for driver-mediated doorbell.] */

/*
 * Build a SEND WQE and pass it to the kernel driver.
 * The driver copies the WQE into the SQ and rings the doorbell.
 *
 * WQE layout for IBV_WR_SEND, single SGE, RC QP:
 *   [0..15]  control segment (16B)
 *   [16..31] data segment (16B)
 *   [32..63] padding (zeroed)
 *
 * ds = 2 (ctrl + 1 data seg, each 16B)
 */
static int pp_post_send_via_driver(struct pingpong_context *ctx)
{
	struct elc_ps_post_send_ioctl_args ps;
	struct mlx5_wqe_ctrl_seg *ctrl;
	struct mlx5_wqe_data_seg *dseg;
	uint8_t fm_ce_se;
	int ret;

	memset(&ps, 0, sizeof(ps));

	ctrl = (struct mlx5_wqe_ctrl_seg *)ps.wqe;
	dseg = (struct mlx5_wqe_data_seg *)(ps.wqe + 16);

	/* control segment */
	fm_ce_se = MLX5_WQE_CTRL_CQ_UPDATE; /* signaled */
	mlx5dv_set_ctrl_seg(ctrl, ctx->sq_cur_post & 0xffff, /* pi */
			    MLX5_OPCODE_SEND, /* opcode */
			    0, /* opmod */
			    ctx->qp_num, /* qp_num */
			    fm_ce_se, /* fm_ce_se */
			    2, /* ds = ctrl + 1 data */
			    0, /* signature */
			    0); /* imm */

	/* data segment */
	mlx5dv_set_data_seg(dseg, ctx->size, ctx->mr->lkey,
			    (uintptr_t)ctx->buf);

	ps.wqe_size_ds = 2;

	ret = ioctl(ctx->drv_fd, ELC_PS_POST_SEND_IOCTL, &ps);
	if (ret < 0) {
		perror("ioctl POST_SEND");
		return -1;
	}

	ctx->sq_cur_post++;
	return 0;
}

/* [SAGIV: NEW - sets up driver-side mappings of SQ, dbrec, UAR via ioctl.
 * No equivalent in original rc_pingpong.c.] */

static int pp_setup_driver_mapping(struct pingpong_context *ctx)
{
	struct elc_ps_map_ioctl_args mr;
	uint32_t sq_total_bytes;
	int ret;

	memset(&mr, 0, sizeof(mr));

	sq_total_bytes = ctx->dv_qp.sq.wqe_cnt * ctx->dv_qp.sq.stride;

	printf("  SQ: buf=%p wqe_cnt=%u stride=%u total=%u\n",
	       ctx->dv_qp.sq.buf, ctx->dv_qp.sq.wqe_cnt, ctx->dv_qp.sq.stride,
	       sq_total_bytes);

	/* Pass userspace VAs - the driver pins pages and resolves PAs */
	mr.sq_va = (uintptr_t)ctx->dv_qp.sq.buf;
	mr.sq_size = sq_total_bytes;
	mr.sq_wqe_cnt = ctx->dv_qp.sq.wqe_cnt;
	mr.sq_stride = ctx->dv_qp.sq.stride;

	mr.dbrec_va = (uintptr_t)ctx->dv_qp.dbrec;
	printf("  dbrec: VA=%p (driver will pin and resolve)\n",
	       ctx->dv_qp.dbrec);

	mr.uar_va = (uintptr_t)ctx->dv_qp.bf.reg;
	printf("  UAR: reg=%p (driver will resolve PA)\n", ctx->dv_qp.bf.reg);

	mr.qp_num = ctx->qp_num;

	ret = ioctl(ctx->drv_fd, ELC_PS_MAP_IOCTL, &mr);
	if (ret < 0) {
		perror("ioctl MAP_RESOURCES");
		return -1;
	}

	printf("  driver mapping established\n");
	return 0;
}

/* [SAGIV: from original rc_pingpong.c - pp_init_ctx simplified:
 * removed ODP, DM, timestamps, comp_channel, use_event, new_send API,
 * inline-data check. Added: mlx5dv_init_obj for QP introspection,
 * driver fd open, and pp_setup_driver_mapping call.] */

static struct pingpong_context *pp_init_ctx(struct ibv_device *ib_dev, int size,
					    int rx_depth, int port)
{
	struct pingpong_context *ctx;

	ctx = calloc(1, sizeof(*ctx));
	if (!ctx)
		return NULL;

	ctx->size = size;
	ctx->rx_depth = rx_depth;
	ctx->drv_fd = -1;

	ctx->buf = memalign(sysconf(_SC_PAGESIZE), size);
	if (!ctx->buf) {
		fprintf(stderr, "Couldn't allocate work buf\n");
		goto err;
	}
	memset(ctx->buf, 0x7b, size);

	ctx->context = ibv_open_device(ib_dev);
	if (!ctx->context) {
		fprintf(stderr, "Couldn't get context for %s\n",
			ibv_get_device_name(ib_dev));
		goto err;
	}

	ctx->pd = ibv_alloc_pd(ctx->context);
	if (!ctx->pd) {
		fprintf(stderr, "Couldn't allocate PD\n");
		goto err;
	}

	ctx->mr = ibv_reg_mr(ctx->pd, ctx->buf, size, IBV_ACCESS_LOCAL_WRITE);
	if (!ctx->mr) {
		fprintf(stderr, "Couldn't register MR\n");
		goto err;
	}

	ctx->cq = ibv_create_cq(ctx->context, rx_depth + 1, NULL, NULL, 0);
	if (!ctx->cq) {
		fprintf(stderr, "Couldn't create CQ\n");
		goto err;
	}

	{
		struct ibv_qp_init_attr init_attr = {
			.send_cq = ctx->cq,
			.recv_cq = ctx->cq,
			.cap     = {
				.max_send_wr  = 1,
				.max_recv_wr  = rx_depth,
				.max_send_sge = 1,
				.max_recv_sge = 1,
			},
			.qp_type = IBV_QPT_RC,
		};

		ctx->qp = ibv_create_qp(ctx->pd, &init_attr);
		if (!ctx->qp) {
			fprintf(stderr, "Couldn't create QP\n");
			goto err;
		}
	}

	ctx->qp_num = ctx->qp->qp_num;

	/* Transition QP to INIT */
	{
		struct ibv_qp_attr attr = {
			.qp_state = IBV_QPS_INIT,
			.pkey_index = 0,
			.port_num = port,
			.qp_access_flags = 0,
		};

		if (ibv_modify_qp(ctx->qp, &attr,
				  IBV_QP_STATE | IBV_QP_PKEY_INDEX |
					  IBV_QP_PORT | IBV_QP_ACCESS_FLAGS)) {
			fprintf(stderr, "Failed to modify QP to INIT\n");
			goto err;
		}
	}

	/* Get mlx5 QP internals via direct verbs */
	{
		struct mlx5dv_obj dv_obj = {};

		dv_obj.qp.in = ctx->qp;
		dv_obj.qp.out = &ctx->dv_qp;

		if (mlx5dv_init_obj(&dv_obj, MLX5DV_OBJ_QP)) {
			fprintf(stderr, "mlx5dv_init_obj failed\n");
			goto err;
		}
	}

	printf("  mlx5 QP internals:\n");
	printf("    SQ: buf=%p wqe_cnt=%u stride=%u\n", ctx->dv_qp.sq.buf,
	       ctx->dv_qp.sq.wqe_cnt, ctx->dv_qp.sq.stride);
	printf("    bf.reg=%p bf.size=%u\n", ctx->dv_qp.bf.reg,
	       ctx->dv_qp.bf.size);
	printf("    dbrec=%p\n", (void *)ctx->dv_qp.dbrec);
	printf("    uar_mmap_offset=0x%lx\n",
	       (unsigned long)ctx->dv_qp.uar_mmap_offset);

	/* Open driver */
	ctx->drv_fd = open("/dev/elctl0", O_RDWR);
	if (ctx->drv_fd < 0) {
		perror("open /dev/elctl0");
		fprintf(stderr, "Is the elmnt_ctl module loaded?\n");
		goto err;
	}

	/* Setup driver mapping */
	if (pp_setup_driver_mapping(ctx)) {
		fprintf(stderr, "Failed to setup driver mapping\n");
		goto err;
	}

	ctx->sq_cur_post = 0;
	return ctx;

err:
	if (ctx->drv_fd >= 0)
		close(ctx->drv_fd);
	if (ctx->qp)
		ibv_destroy_qp(ctx->qp);
	if (ctx->cq)
		ibv_destroy_cq(ctx->cq);
	if (ctx->mr)
		ibv_dereg_mr(ctx->mr);
	if (ctx->pd)
		ibv_dealloc_pd(ctx->pd);
	if (ctx->context)
		ibv_close_device(ctx->context);
	free(ctx->buf);
	free(ctx);
	return NULL;
}

/* [SAGIV: from original rc_pingpong.c - pp_close_ctx simplified:
 * removed DM, comp_channel, error checking on destroy.
 * Added: driver unmap ioctl and fd close.] */
static int pp_close_ctx(struct pingpong_context *ctx)
{
	if (ctx->drv_fd >= 0) {
		ioctl(ctx->drv_fd, ELC_PS_UNMAP_IOCTL);
		close(ctx->drv_fd);
	}

	ibv_destroy_qp(ctx->qp);
	ibv_destroy_cq(ctx->cq);
	ibv_dereg_mr(ctx->mr);
	ibv_dealloc_pd(ctx->pd);
	ibv_close_device(ctx->context);
	free(ctx->buf);
	free(ctx);
	return 0;
}

/* [SAGIV: from original rc_pingpong.c - usage and main simplified:
 * removed options: -m (mtu), -e (events), -o (ODP), -P (prefetch),
 * -t (timestamps), -c (contiguous-mr), -j (dm), -N (new-send),
 * -v (validate). Removed corresponding logic from main loop.
 * Changed pp_post_send calls to pp_post_send_via_driver.
 * Removed parse_single_wc helper, inlined simpler WC handling.] */

static void usage(const char *argv0)
{
	printf("Usage:\n");
	printf("  %s            start server and wait for connection\n", argv0);
	printf("  %s <host>     connect to server at <host>\n", argv0);
	printf("\n");
	printf("Options:\n");
	printf("  -p, --port=<port>      TCP port (default 18515)\n");
	printf("  -d, --ib-dev=<dev>     IB device (default first found)\n");
	printf("  -i, --ib-port=<port>   IB port (default 1)\n");
	printf("  -s, --size=<size>      message size (default 4096)\n");
	printf("  -r, --rx-depth=<dep>   recv depth (default 500)\n");
	printf("  -n, --iters=<iters>    iterations (default 1000)\n");
	printf("  -l, --sl=<sl>          service level (default 0)\n");
	printf("  -g, --gid-idx=<idx>    GID index (default -1)\n");
}

int main(int argc, char *argv[])
{
	struct ibv_device **dev_list;
	struct ibv_device *ib_dev = NULL;
	struct pingpong_context *ctx;
	struct pingpong_dest my_dest;
	struct pingpong_dest *rem_dest;
	struct timeval start, end;
	char *ib_devname = NULL;
	char *servername = NULL;
	unsigned int port = 18515;
	int ib_port = 1;
	unsigned int size = 4096;
	unsigned int rx_depth = 500;
	unsigned int iters = 1000;
	int routs;
	int rcnt, scnt;
	int sl = 0;
	int gidx = -1;
	char gid[33];
	struct ibv_port_attr portinfo;

	srand48(getpid() * time(NULL));

	while (1) {
		int c;
		static struct option long_options[] = {
			{ .name = "port", .has_arg = 1, .val = 'p' },
			{ .name = "ib-dev", .has_arg = 1, .val = 'd' },
			{ .name = "ib-port", .has_arg = 1, .val = 'i' },
			{ .name = "size", .has_arg = 1, .val = 's' },
			{ .name = "rx-depth", .has_arg = 1, .val = 'r' },
			{ .name = "iters", .has_arg = 1, .val = 'n' },
			{ .name = "sl", .has_arg = 1, .val = 'l' },
			{ .name = "gid-idx", .has_arg = 1, .val = 'g' },
			{},
		};

		c = getopt_long(argc, argv, "p:d:i:s:r:n:l:g:", long_options,
				NULL);
		if (c == -1)
			break;

		switch (c) {
		case 'p':
			port = strtoul(optarg, NULL, 0);
			break;
		case 'd':
			ib_devname = strdupa(optarg);
			break;
		case 'i':
			ib_port = strtol(optarg, NULL, 0);
			break;
		case 's':
			size = strtoul(optarg, NULL, 0);
			break;
		case 'r':
			rx_depth = strtoul(optarg, NULL, 0);
			break;
		case 'n':
			iters = strtoul(optarg, NULL, 0);
			break;
		case 'l':
			sl = strtol(optarg, NULL, 0);
			break;
		case 'g':
			gidx = strtol(optarg, NULL, 0);
			break;
		default:
			usage(argv[0]);
			return 1;
		}
	}

	if (optind == argc - 1)
		servername = strdupa(argv[optind]);
	else if (optind < argc) {
		usage(argv[0]);
		return 1;
	}

	dev_list = ibv_get_device_list(NULL);
	if (!dev_list) {
		perror("Failed to get IB devices list");
		return 1;
	}

	if (!ib_devname) {
		ib_dev = *dev_list;
		if (!ib_dev) {
			fprintf(stderr, "No IB devices found\n");
			return 1;
		}
	} else {
		for (int i = 0; dev_list[i]; ++i)
			if (!strcmp(ibv_get_device_name(dev_list[i]),
				    ib_devname)) {
				ib_dev = dev_list[i];
				break;
			}
		if (!ib_dev) {
			fprintf(stderr, "IB device %s not found\n", ib_devname);
			return 1;
		}
	}

	printf("Using device: %s\n", ibv_get_device_name(ib_dev));

	ctx = pp_init_ctx(ib_dev, size, rx_depth, ib_port);
	if (!ctx)
		return 1;

	routs = pp_post_recv(ctx, ctx->rx_depth);
	if (routs < ctx->rx_depth) {
		fprintf(stderr, "Couldn't post receive (%d)\n", routs);
		return 1;
	}

	if (ibv_query_port(ctx->context, ib_port, &portinfo)) {
		fprintf(stderr, "Couldn't get port info\n");
		return 1;
	}

	my_dest.lid = portinfo.lid;
	if (portinfo.link_layer != IBV_LINK_LAYER_ETHERNET && !my_dest.lid) {
		fprintf(stderr, "Couldn't get local LID\n");
		return 1;
	}

	if (gidx >= 0) {
		if (ibv_query_gid(ctx->context, ib_port, gidx, &my_dest.gid)) {
			fprintf(stderr, "Can't read sgid of index %d\n", gidx);
			return 1;
		}
	} else {
		memset(&my_dest.gid, 0, sizeof(my_dest.gid));
	}

	my_dest.qpn = ctx->qp_num;
	my_dest.psn = lrand48() & 0xffffff;
	inet_ntop(AF_INET6, &my_dest.gid, gid, sizeof(gid));
	printf("  local:  LID 0x%04x, QPN 0x%06x, PSN 0x%06x, GID %s\n",
	       my_dest.lid, my_dest.qpn, my_dest.psn, gid);

	if (servername)
		rem_dest = pp_client_exch_dest(servername, port, &my_dest);
	else
		rem_dest = pp_server_exch_dest(ctx, ib_port, port, sl, &my_dest,
					       gidx);

	if (!rem_dest)
		return 1;

	inet_ntop(AF_INET6, &rem_dest->gid, gid, sizeof(gid));
	printf("  remote: LID 0x%04x, QPN 0x%06x, PSN 0x%06x, GID %s\n",
	       rem_dest->lid, rem_dest->qpn, rem_dest->psn, gid);

	if (servername)
		if (pp_connect_ctx(ctx, ib_port, my_dest.psn, sl, rem_dest,
				   gidx))
			return 1;

	ctx->pending = PINGPONG_RECV_WRID;

	if (servername) {
		/* Client sends first */
		if (pp_post_send_via_driver(ctx)) {
			fprintf(stderr, "Couldn't post send\n");
			return 1;
		}
		ctx->pending |= PINGPONG_SEND_WRID;
	}

	gettimeofday(&start, NULL);

	rcnt = scnt = 0;
	while (rcnt < (int)iters || scnt < (int)iters) {
		struct ibv_wc wc[2];
		int ne, i;

		do {
			ne = ibv_poll_cq(ctx->cq, 2, wc);
			if (ne < 0) {
				fprintf(stderr, "poll CQ failed %d\n", ne);
				return 1;
			}
		} while (ne < 1);

		for (i = 0; i < ne; ++i) {
			if (wc[i].status != IBV_WC_SUCCESS) {
				fprintf(stderr,
					"Failed status %s (%d) for wr_id %d\n",
					ibv_wc_status_str(wc[i].status),
					wc[i].status, (int)wc[i].wr_id);
				return 1;
			}

			switch ((int)wc[i].wr_id) {
			case PINGPONG_SEND_WRID:
				++scnt;
				break;

			case PINGPONG_RECV_WRID:
				if (--routs <= 1) {
					routs += pp_post_recv(
						ctx, ctx->rx_depth - routs);
					if (routs < ctx->rx_depth) {
						fprintf(stderr,
							"Couldn't post receive (%d)\n",
							routs);
						return 1;
					}
				}
				++rcnt;
				break;

			default:
				fprintf(stderr, "Unknown wr_id %d\n",
					(int)wc[i].wr_id);
				return 1;
			}

			ctx->pending &= ~(int)wc[i].wr_id;
			if (scnt < (int)iters && !ctx->pending) {
				if (pp_post_send_via_driver(ctx)) {
					fprintf(stderr, "Couldn't post send\n");
					return 1;
				}
				ctx->pending =
					PINGPONG_RECV_WRID | PINGPONG_SEND_WRID;
			}
		}
	}

	gettimeofday(&end, NULL);

	{
		float usec = (end.tv_sec - start.tv_sec) * 1000000 +
			     (end.tv_usec - start.tv_usec);
		long long bytes = (long long)size * iters * 2;

		printf("%d iters in %.2f usec = %.2f usec/iter (%.2f Mbit/sec)\n",
		       iters, usec, usec / iters, bytes * 8.0 / usec);
	}

	free(rem_dest);
	pp_close_ctx(ctx);
	ibv_free_device_list(dev_list);
	return 0;
}
