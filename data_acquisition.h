/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _DATA_ACQUISITION_H_
#define _DATA_ACQUISITION_H_

/*
 * Shared between kernel driver and userspace application.
 * <linux/types.h> is usable from both kernel and userspace,
 * which is why it (rather than <stdint.h>) is used here.
 */
#include <linux/types.h>
#include <linux/ioctl.h>

#define DATA_ACQ_DEVICE "/dev/data_acquisition"

/*
 * 1 MiB capture / input staging buffer.
 */
#define DATA_ACQ_MAX_BYTES (1024 * 1024)

enum data_acq_state {
	DATA_ACQ_STATE_IDLE = 0,
	DATA_ACQ_STATE_ARMED,
	DATA_ACQ_STATE_CAPTURING,
	DATA_ACQ_STATE_READY,
	DATA_ACQ_STATE_ERROR,
};

struct data_acquisition_config {
	__u32 blocks;
	__u32 block_size;
	__u32 sample_rate;
	__u32 channel_mask;
};

struct data_acquisition_status {
	__u32 state;
	__u32 bytes_ready;
	__u64 sequence;
};

#define DATA_ACQ_IOC_MAGIC 'D'

#define DATA_ACQ_SET_CONFIG \
	_IOW(DATA_ACQ_IOC_MAGIC, 1, struct data_acquisition_config)

#define DATA_ACQ_START \
	_IO(DATA_ACQ_IOC_MAGIC, 2)

#define DATA_ACQ_GET_STATUS \
	_IOR(DATA_ACQ_IOC_MAGIC, 3, struct data_acquisition_status)

#define DATA_ACQ_RESET \
	_IO(DATA_ACQ_IOC_MAGIC, 4)

#endif /* _DATA_ACQUISITION_H_ */
