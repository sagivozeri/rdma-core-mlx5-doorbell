/*
 * Proprietary and Confidential:
 *
 * This software and associated documentation files (the "Software") are licensed
 * under separate commercial agreement. Unauthorized use, disclosure, or distribution
 * are prohibited.
 *
 * Copyright (c) 2025-2026 Element Labs Ltd or its affiliates.
 * All rights reserved.
 */

#ifndef _ELEMENT_CTL_UAPI_H_
#define _ELEMENT_CTL_UAPI_H_

#include <linux/types.h>

/*
 * Memory mapping flags for ELC_MEM_IOCTL.
 * ELC_MEM_MAP_FLAG_READ_ONLY: Create a read-only mapping.
 */
#define ELC_MEM_MAP_FLAG_READ_ONLY (1UL << 0)

enum elc_reg_ioctl_opcode {
	ELC_REG_OPCODE_READ = 1,
	ELC_REG_OPCODE_WRITE,
};

/**
 * struct elc_reg_ioctl_args - Arguments for EL_REG_IOCTL.
 * @addr: The register address to read or write.
 * @val: Register value read or register value to write.
 * @opcode: Read or write operation.
 */
struct elc_reg_ioctl_args {
	__u64 addr;
	__u32 val;
	__u32 opcode;
};

enum elc_irq_req_ioctl_opcode {
	ELC_IRQ_REQ_OPCODE_ALLOC = 1,
	ELC_IRQ_REQ_OPCODE_FREE,
};

/**
 * struct elc_irq_req_ioctl_args - Arguments for EL_IRQ_REQ_IOCTL.
 * @num_irqs: Number of IRQs to request.
 * @irq: Allocated IRQ number.
 * @opcode: Allocate or free operation.
 * @pad: Padding.
 */
struct elc_irq_req_ioctl_args {
	__u32 num_irqs;
	__u32 irq;
	__u32 opcode;
	__u32 pad;
};

/**
 * struct elc_irq_wait_ioctl_args - Arguments for EL_IRQ_WAIT_IOCTL.
 * @irq: IRQ number to wait for.
 * @timeout_ms: Timeout in milliseconds.
 */
struct elc_irq_wait_ioctl_args {
	__u32 irq;
	__u32 timeout_ms;
};

enum elc_debug_ioctl_type {
	ELC_DEBUG_TYPE_STATS = 1,
};

/**
 * struct elc_debug_stats - Debug statistics.
 * @num_irqs_received: Number of received interrupts.
 * @pad: Padding for alignment.
 */
struct elc_debug_stats {
	__u32 num_irqs_received;
	__u32 pad;
};

/**
 * struct elc_debug_ioctl_args - Arguments for EL_DEBUG_IOCTL.
 * @type: Type of debug operation.
 * @pad: Padding for alignment.
 * @data: Union containing debug data structures.
 * @data.stats: Debug statistics.
 */
struct elc_debug_ioctl_args {
	__u32 type;
	__u32 pad;

	union {
		struct elc_debug_stats stats;
	} data;
};

/**
 * enum elc_mem_ioctl_opcode - Memory MMU operation codes.
 * @ELC_MEM_OPCODE_CREATE_CONTEXT: Create MMU context.
 * @ELC_MEM_OPCODE_DESTROY_CONTEXT: Destroy MMU context.
 * @ELC_MEM_OPCODE_MAP: Map a user memory region.
 * @ELC_MEM_OPCODE_UNMAP: Unmap a user memory region.
 * @ELC_MEM_OPCODE_READ: Read from a device memory region.
 * @ELC_MEM_OPCODE_WRITE: Write to a device memory region.
 * @ELC_MEM_OPCODE_MAX: Maximum number of operations.
 */
enum elc_mem_ioctl_opcode {
	ELC_MEM_OPCODE_CREATE_CONTEXT = 1,
	ELC_MEM_OPCODE_DESTROY_CONTEXT,
	ELC_MEM_OPCODE_MAP,
	ELC_MEM_OPCODE_UNMAP,
	ELC_MEM_OPCODE_READ,
	ELC_MEM_OPCODE_WRITE,
	ELC_MEM_OPCODE_MAX,
};

/**
 * struct elc_mem_ioctl_args - Arguments for ELC_MEM_IOCTL.
 * @user_addr: User virtual address.
 * @device_addr: Device address.
 * @size: Size of memory region.
 * @opcode: Operation to perform.
 * @ctx_id: MMU context ID (output for CREATE_CTX, input for others).
 * @flags: Memory mapping flags (used for MAP).
 * @pad: Padding for 64-bit alignment.
 */
struct elc_mem_ioctl_args {
	__u64 user_addr;
	__u64 device_addr;
	__u64 size;
	__u32 opcode;
	__u32 ctx_id;
	__u32 flags;
	__u32 pad;
};

/**
 * enum elc_info_type - Types of information that can be queried.
 * @ELC_INFO_TYPE_DEVICE: Device information.
 * @ELC_INFO_TYPE_MAX: Maximum number of info types.
 */
enum elc_info_type {
	ELC_INFO_TYPE_DEVICE = 1,
	ELC_INFO_TYPE_MAX,
};

/**
 * enum elc_mmu_stats_type - Types of MMU statistics that can be queried.
 * @ELC_MMU_STATS_TYPE_CTX_FAULT: Context-specific page fault and access error statistics.
 * @ELC_MMU_STATS_TYPE_CACHE: Cache hit/miss statistics across all MMU contexts.
 * @ELC_MMU_STATS_TYPE_TRANS_LAYER: Translation layer statistics for FTLB and TCU.
 * @ELC_MMU_STATS_TYPE_PTW_HOP: Page table walker hop statistics.
 * @ELC_MMU_STATS_TYPE_MAX: Maximum number of MMU statistics types.
 */
enum elc_mmu_stats_type {
	ELC_MMU_STATS_TYPE_CTX_FAULT = 1,
	ELC_MMU_STATS_TYPE_CACHE,
	ELC_MMU_STATS_TYPE_TRANS_LAYER,
	ELC_MMU_STATS_TYPE_PTW_HOP,
	ELC_MMU_STATS_TYPE_MAX,
};

/**
 * enum elc_device_type - Types of devices.
 * @ELC_DEVICE_TYPE_ASIC: ASIC device.
 * @ELC_DEVICE_TYPE_PLDM: PLDM device.
 * @ELC_DEVICE_TYPE_FPGA: FPGA device.
 * @ELC_DEVICE_TYPE_SIM: Simulator device.
 * @ELC_DEVICE_TYPE_MOCK: Mock device (no HW communication).
 * @ELC_DEVICE_TYPE_MAX: Maximum number of device types.
 */
enum elc_device_type {
	ELC_DEVICE_TYPE_ASIC = 1,
	ELC_DEVICE_TYPE_PLDM,
	ELC_DEVICE_TYPE_FPGA,
	ELC_DEVICE_TYPE_SIM,
	ELC_DEVICE_TYPE_MOCK,
	ELC_DEVICE_TYPE_MAX,
};

/**
 * struct elc_device_info - Device capabilities and status.
 * @dev_type: Device type (according to enum elc_device_type).
 * @mmu_enabled: Whether MMU is enabled.
 * @pad: Padding for 64-bit alignment.
 */
struct elc_device_info {
	__u8 dev_type;
	__u8 mmu_enabled;
	__u8 pad[6];
};

/**
 * struct elc_info_ioctl_args - Arguments for ELC_INFO_IOCTL
 * @type: Type of information requested.
 * @pad: Padding for 64-bit alignment.
 * @info: Union of all possible info structures.
 * @info.device: Device information.
 */
struct elc_info_ioctl_args {
	__u32 type;
	__u32 pad;
	union {
		struct elc_device_info device;
	} info;
};

#define ELC_FW_NAME_MAX_LEN 32

/**
 * struct elc_fw_init_info - Init and fini fw channel using ELC_FW_COMM_IOCTL.
 *
 * @user_name: Name of the user - relevant only for init.
 * @fw_channel_handle: FW channel handle.
 * @pad: Padding for alignment.
 */
struct elc_fw_init_info {
	char user_name[ELC_FW_NAME_MAX_LEN];
	__u32 fw_channel_handle;
	__u32 pad;
};

/**
 * struct elc_fw_msg_info - FW message information using ELC_FW_COMM_IOCTL.
 *
 * @op_code: Operation code.
 * @msg_size: Size of the message in bytes.
 * @fw_channel_handle: FW channel handle.
 * @priority: Message priority.
 * @request_ack: Request an ack.
 * @payload_present: Payload present.
 * @timeout_in_milli: Wait for ack timeout in milliseconds.
 * @msg_handle: Message handle to wait for response.
 * @resp_buf_size: Response buffer size in bytes as input, actual response size as output.
 * @pad: Padding for alignment.
 * @msg_user_addr: User address of the message.
 * @resp_buf_user_addr: User address of the response buffer.
 */
struct elc_fw_msg_info {
	__u32 op_code;
	__u32 msg_size;
	__u32 fw_channel_handle;
	__u32 priority;
	__u32 request_ack;
	__u32 payload_present;
	__u32 timeout_in_milli;
	__u32 msg_handle;
	__u32 resp_buf_size;
	__u32 pad;
	__u64 msg_user_addr;
	__u64 resp_buf_user_addr;
};

/**
 * struct elc_fw_wait_for_response - Wait for response from FW.
 *
 * @fw_channel_handle: FW channel handle.
 * @msg_handle: Message handle to wait for response.
 * @timeout_in_milli: Timeout in milliseconds.
 */
struct elc_fw_wait_for_response {
	__u32 fw_channel_handle;
	__u32 msg_handle;
	__u32 timeout_in_milli;
};

/**
 * enum elc_fw_comm_ioctl_type - FW operation codes.
 * @ELC_FW_TYPE_INIT: Initialize FW channel.
 * @ELC_FW_TYPE_FINI: Finalize FW channel.
 * @ELC_FW_TYPE_SEND_MSG_SYNC: Send synced message to FW.
 * @ELC_FW_TYPE_SEND_MSG_ASYNC: Send async message to FW.
 * @ELC_FW_TYPE_WAIT_FOR_RESPONSE: Wait for response from FW.
 */
enum elc_fw_comm_ioctl_type {
	ELC_FW_TYPE_INIT = 1,
	ELC_FW_TYPE_FINI,
	ELC_FW_TYPE_SEND_MSG_SYNC,
	ELC_FW_TYPE_SEND_MSG_ASYNC,
	ELC_FW_TYPE_WAIT_FOR_RESPONSE,
};

/**
 * struct elc_fw_comm_ioctl_args - Arguments for ELC_FW_COMM_IOCTL.
 * @type: Type of FW operation.
 * @pad: Padding for alignment.
 * @data: Union of all possible FW operation structures.
 * @data.init: Init FW channel.
 * @data.msg_info: FW message information.
 * @data.resp_info: Wait for response.
 */
struct elc_fw_comm_ioctl_args {
	__u32 type;
	__u32 pad;
	union {
		struct elc_fw_init_info init;
		struct elc_fw_msg_info msg_info;
		struct elc_fw_wait_for_response resp_info;
	} data;
};

/**
 * struct elc_mmu_stats_ioctl_args - Arguments for ELC_MMU_STATS_IOCTL.
 * @type: Type of MMU statistics operation (enum elc_mmu_stats_type).
 * @ctx_id: Context ID for which MMU statistics are requested.
 * @data: Pointer to a user buffer where MMU statistics will be written by the driver.
 * @data_size: Size of the buffer pointed to by @data, in bytes.
 * @pad: Padding for 64-bit alignment.
 *
 * This structure is used to request MMU statistics for a specific context. The user allocates
 * a buffer and provides its address and size via @data and @data_size, and specifies the
 * context of interest with @ctx_id. The driver fills the buffer with statistics data
 * corresponding to the requested context, including page fault counts and access error counts.
 */
struct elc_mmu_stats_ioctl_args {
	__u32 type;
	__u32 ctx_id;
	__u64 data;
	__u32 data_size;
	__u32 pad;
};

/**
 * struct elc_ring_alloc_ioctl_args - Arguments for ELC_RING_ALLOC_IOCTL.
 * @size: Size of the ring buffer to allocate.
 * @pad: Padding for 64-bit alignment.
 * @dev_addr: Device address of the allocated ring buffer (output).
 */
struct elc_ring_alloc_ioctl_args {
	__u32 size;
	__u32 pad;
	__u64 dev_addr;
};

/**
 * struct elc_ring_free_ioctl_args - Arguments for ELC_RING_FREE_IOCTL.
 * @dev_addr: Device address of the ring buffer to free.
 */
struct elc_ring_free_ioctl_args {
	__u64 dev_addr;
};

/**
 * struct elc_notify_cmd_ioctl_args - Arguments for ELC_NOTIFY_CMD_IOCTL.
 * @param: Parameter to send with the notify command (reserved for future use).
 */
struct elc_notify_cmd_ioctl_args {
	__u64 param;
};

#define ELC_PS_MAX_SQ_PAGES 16
#define ELC_PS_WQEBB_SIZE 64

/**
 * struct elc_ps_map_ioctl_args - Arguments for ELC_PS_MAP_IOCTL.
 * @sq_va: Userspace VA of SQ buffer start (driver pins and resolves pages).
 * @sq_size: Total SQ buffer size in bytes.
 * @sq_wqe_cnt: Number of WQEs in the SQ ring.
 * @sq_stride: Bytes per WQEBB (always 64 for mlx5).
 * @dbrec_va: Userspace VA of doorbell record (driver pins and resolves page).
 * @uar_va: Userspace VA of UAR doorbell register (driver resolves PA).
 * @qp_num: QP number for ctrl segment validation.
 */
struct elc_ps_map_ioctl_args {
	__u64 sq_va;
	__u32 sq_size;
	__u32 sq_wqe_cnt;
	__u32 sq_stride;
	__u32 pad0;
	__u64 dbrec_va;
	__u64 uar_va;
	__u32 qp_num;
	__u32 pad1;
};

/**
 * struct elc_ps_post_send_ioctl_args - Arguments for ELC_PS_POST_SEND_IOCTL.
 * @wqe: Complete WQE (ctrl + data segments, up to one WQEBB).
 * @wqe_size_ds: WQE size in 16-byte DS units.
 * @pad: Padding for alignment.
 */
struct elc_ps_post_send_ioctl_args {
	__u8 wqe[ELC_PS_WQEBB_SIZE];
	__u32 wqe_size_ds;
	__u32 pad;
};

#define ELC_MBOX_LATENCY_HIST_NUM_BINS 15

/**
 * struct elc_mbox_channel_latency - Latency histogram for the mailbox.
 * @bins: Histogram bin counts, indexed by latency bucket.
 */
struct elc_mbox_channel_latency {
	__u64 bins[ELC_MBOX_LATENCY_HIST_NUM_BINS];
};

/**
 * struct elc_mbox_latency_ioctl_args - Arguments for ELC_MBOX_LATENCY_IOCTL.
 * @data: User pointer to a single elc_mbox_channel_latency entry (output).
 *        May be set to 0 to skip data retrieval.
 */
struct elc_mbox_latency_ioctl_args {
	__u64 data;
};

/**
 * enum elc_ioctl_num - IOCTL command numbers.
 * @ELC_IOCTL_NUM_REG: Register access IOCTL number.
 * @ELC_IOCTL_NUM_IRQ_REQ: IRQ request IOCTL number.
 * @ELC_IOCTL_NUM_IRQ_WAIT: IRQ wait IOCTL number.
 * @ELC_IOCTL_NUM_DEBUG: Debug IOCTL number.
 * @ELC_IOCTL_NUM_MEM: Memory operations IOCTL number.
 * @ELC_IOCTL_NUM_INFO: Information IOCTL number.
 * @ELC_IOCTL_NUM_FW_COMM: FW communication test IOCTL number.
 * @ELC_IOCTL_NUM_DEVICE: Device Configuration IOCTL number.
 * @ELC_IOCTL_NUM_DEPRECATED: Reserved for future use.
 * @ELC_IOCTL_NUM_MMU_STATS: MMU statistics IOCTL number.
 * @ELC_IOCTL_NUM_RING_ALLOC: Ring buffer allocation IOCTL number.
 * @ELC_IOCTL_NUM_RING_FREE: Ring buffer free IOCTL number.
 * @ELC_IOCTL_NUM_NOTIFY_CMD: Notify command IOCTL number.
 * @ELC_IOCTL_NUM_MBOX_LATENCY: Mailbox latency histogram IOCTL number.
 * @ELC_IOCTL_NUM_PS_MAP: Post-send map resources IOCTL number.
 * @ELC_IOCTL_NUM_PS_POST_SEND: Post-send doorbell IOCTL number.
 * @ELC_IOCTL_NUM_PS_UNMAP: Post-send unmap resources IOCTL number.
 * @ELC_IOCTL_NUM_MAX: Maximum IOCTL number.
 */
enum elc_ioctl_num {
	ELC_IOCTL_NUM_REG = 1,
	ELC_IOCTL_NUM_IRQ_REQ,
	ELC_IOCTL_NUM_IRQ_WAIT,
	ELC_IOCTL_NUM_DEBUG,
	ELC_IOCTL_NUM_MEM,
	ELC_IOCTL_NUM_INFO,
	ELC_IOCTL_NUM_FW_COMM,
	ELC_IOCTL_NUM_DEVICE,
	ELC_IOCTL_NUM_DEPRECATED,
	ELC_IOCTL_NUM_MMU_STATS,
	ELC_IOCTL_NUM_RING_ALLOC,
	ELC_IOCTL_NUM_RING_FREE,
	ELC_IOCTL_NUM_NOTIFY_CMD,
	ELC_IOCTL_NUM_MBOX_LATENCY,
	ELC_IOCTL_NUM_PS_MAP,
	ELC_IOCTL_NUM_PS_POST_SEND,
	ELC_IOCTL_NUM_PS_UNMAP,
	ELC_IOCTL_NUM_MAX
};

/* IOCTLs for control device */
#define ELC_REG_IOCTL _IOWR('O', ELC_IOCTL_NUM_REG, struct elc_reg_ioctl_args)
#define ELC_IRQ_REQ_IOCTL _IOWR('O', ELC_IOCTL_NUM_IRQ_REQ, struct elc_irq_req_ioctl_args)
#define ELC_IRQ_WAIT_IOCTL _IOWR('O', ELC_IOCTL_NUM_IRQ_WAIT, struct elc_irq_wait_ioctl_args)
#define ELC_DEBUG_IOCTL _IOWR('O', ELC_IOCTL_NUM_DEBUG, struct elc_debug_ioctl_args)
#define ELC_MEM_IOCTL _IOWR('O', ELC_IOCTL_NUM_MEM, struct elc_mem_ioctl_args)
#define ELC_INFO_IOCTL _IOWR('O', ELC_IOCTL_NUM_INFO, struct elc_info_ioctl_args)
#define ELC_FW_COMM_IOCTL _IOWR('O', ELC_IOCTL_NUM_FW_COMM, struct elc_fw_comm_ioctl_args)
#define ELC_DEPRECATED_IOCTL _IOWR('O', ELC_IOCTL_NUM_DEPRECATED, void *)
#define ELC_MMU_STATS_IOCTL _IOWR('O', ELC_IOCTL_NUM_MMU_STATS, struct elc_mmu_stats_ioctl_args)
#define ELC_RING_ALLOC_IOCTL _IOWR('O', ELC_IOCTL_NUM_RING_ALLOC, struct elc_ring_alloc_ioctl_args)
#define ELC_RING_FREE_IOCTL _IOWR('O', ELC_IOCTL_NUM_RING_FREE, struct elc_ring_free_ioctl_args)
#define ELC_NOTIFY_CMD_IOCTL _IOW('O', ELC_IOCTL_NUM_NOTIFY_CMD, struct elc_notify_cmd_ioctl_args)
#define ELC_MBOX_LATENCY_IOCTL \
	_IOWR('O', ELC_IOCTL_NUM_MBOX_LATENCY, struct elc_mbox_latency_ioctl_args)
#define ELC_PS_MAP_IOCTL _IOW('O', ELC_IOCTL_NUM_PS_MAP, struct elc_ps_map_ioctl_args)
#define ELC_PS_POST_SEND_IOCTL \
	_IOW('O', ELC_IOCTL_NUM_PS_POST_SEND, struct elc_ps_post_send_ioctl_args)
#define ELC_PS_UNMAP_IOCTL _IO('O', ELC_IOCTL_NUM_PS_UNMAP)

#endif /* _ELEMENT_CTL_UAPI_H_ */
