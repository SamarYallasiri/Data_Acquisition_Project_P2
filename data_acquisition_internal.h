/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _DATA_ACQUISITION_INTERNAL_H_
#define _DATA_ACQUISITION_INTERNAL_H_

#include <linux/types.h>
#include <linux/cdev.h>
#include <linux/mutex.h>
#include <linux/wait.h>
#include <linux/workqueue.h>
#include <linux/gpio/consumer.h>

#include "data_acquisition.h"

struct data_acquisition_dev {
	struct cdev cdev;

	struct mutex lock;
	wait_queue_head_t readq;
	struct work_struct capture_work;

	enum data_acq_state state;
	struct data_acquisition_config cfg;

	/*
	 * Capture buffer handed back to userspace via read().
	 * Size: DATA_ACQ_MAX_BYTES.
	 */
	u8 *buffer;
	size_t bytes_ready;
	u64 sequence;

	bool trigger_pending;

	/*
	 * Staging buffer for data received via write().
	 *
	 * This holds the contents obtained from input.txt through
	 * the existing USB data path (received in userspace by
	 * user_app.c and handed to the driver with write()).
	 *
	 * Size: DATA_ACQ_MAX_BYTES.
	 */
	u8 *input_buffer;
	size_t input_bytes;

	struct gpio_desc *trigger_gpio;
	struct gpio_desc *led_gpio;
	int trigger_irq;
};

extern struct data_acquisition_dev *data_acq;

#endif /* _DATA_ACQUISITION_INTERNAL_H_ */
