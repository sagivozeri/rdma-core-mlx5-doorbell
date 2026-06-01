/* SPDX-License-Identifier: GPL-2.0 OR BSD-2-Clause */
#ifndef _EL_POST_SEND_IOCTL_H
#define _EL_POST_SEND_IOCTL_H

#ifdef __KERNEL__
#include <linux/types.h>
#include <linux/ioctl.h>
#else
#include <stdint.h>
#include <sys/ioctl.h>
#endif

#define EL_PS_MAX_SQ_PAGES 16
#define EL_PS_WQEBB_SIZE   64

/*
 * MAP_RESOURCES - pass physical addresses of SQ, dbrec, and UAR
 * to the driver. The driver will vmap/ioremap them.
 */
struct el_ps_map_resources {
	uint64_t sq_phys_addrs[EL_PS_MAX_SQ_PAGES];
	uint32_t sq_num_pages;
	uint32_t sq_wqe_cnt;
	uint32_t sq_stride;       /* bytes per WQEBB (always 64 for mlx5) */
	uint64_t dbrec_phys;      /* physical address of dbrec page */
	uint32_t dbrec_offset;    /* byte offset of send dbrec within page */
	uint64_t uar_va;          /* userspace VA of UAR doorbell register (bf.reg) */
	uint32_t qp_num;          /* QP number for ctrl segment */
};

/*
 * POST_SEND - pass a pre-built WQE to the driver.
 * The driver copies it into the SQ and rings the doorbell.
 */
struct el_ps_post_send {
	uint8_t  wqe[EL_PS_WQEBB_SIZE]; /* complete WQE (ctrl + data segs) */
	uint32_t wqe_size_ds;           /* WQE size in 16-byte DS units */
};

#define EL_PS_IOC_MAGIC 'E'
#define EL_PS_IOC_MAP_RESOURCES _IOW(EL_PS_IOC_MAGIC, 1, struct el_ps_map_resources)
#define EL_PS_IOC_POST_SEND     _IOW(EL_PS_IOC_MAGIC, 2, struct el_ps_post_send)
#define EL_PS_IOC_UNMAP         _IO(EL_PS_IOC_MAGIC, 3)

#endif /* _EL_POST_SEND_IOCTL_H */
