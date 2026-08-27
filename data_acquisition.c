// SPDX-License-Identifier: GPL-2.0

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/mutex.h>
#include <linux/wait.h>
#include <linux/poll.h>
#include <linux/workqueue.h>
#include <linux/gpio/consumer.h>
#include <linux/interrupt.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/string.h>

#include "data_acquisition.h"
#include "data_acquisition_internal.h"

#define DRIVER_NAME "data_acquisition"

struct data_acquisition_dev *data_acq;

static dev_t data_acq_devt;
static struct class *data_acq_class;


/*
 * ============================================================
 * GPIO INTERRUPT  (UNCHANGED)
 * ============================================================
 *
 * GPIO17 is connected to the push button.
 *
 * Button press:
 *
 * GPIO17 HIGH -> LOW
 *
 * generates falling-edge interrupt.
 */

static irqreturn_t data_acquisition_gpio_irq(
		int irq,
		void *dev_id)
{
	struct data_acquisition_dev *d = dev_id;

	/*
	 * Turn LED ON immediately.
	 *
	 * LED is GPIO27.
	 */
	gpiod_set_value_cansleep(
		d->led_gpio,
		1);

	pr_info(
		"data_acquisition: GPIO LED ON (trigger pressed)\n");

	/*
	 * Tell worker that acquisition
	 * has been requested.
	 */
	d->trigger_pending = true;

	/*
	 * Do NOT perform acquisition
	 * inside interrupt context.
	 */
	schedule_work(&d->capture_work);

	return IRQ_HANDLED;
}


/*
 * ============================================================
 * DATA ACQUISITION
 * ============================================================
 *
 * MODIFIED:
 *
 * Previously this generated fake/placeholder ADC data.
 *
 * It now uses the real data that was received via write(),
 * which represents the contents of input.txt obtained through
 * the existing USB data path. GPIO/IRQ/LED logic above and
 * below this function is unchanged.
 */

static int data_acquisition_do_capture(
		struct data_acquisition_dev *d)
{
	size_t len;

	/*
	 * No data has been delivered yet via write().
	 *
	 * This is the "invalid/empty input data" case.
	 */
	if (!d->input_bytes) {

		pr_err(
			"data_acquisition: capture triggered with no input data (write input.txt data first)\n");

		return -ENODATA;
	}

	len = d->input_bytes;

	if (len > DATA_ACQ_MAX_BYTES)
		len = DATA_ACQ_MAX_BYTES;

	memcpy(
		d->buffer,
		d->input_buffer,
		len);

	d->bytes_ready = len;

	d->sequence++;

	pr_info(
		"data_acquisition: capture data ready, %zu bytes (capture #%llu)\n",
		len,
		(unsigned long long)d->sequence);

	return 0;
}


/*
 * ============================================================
 * CAPTURE WORKER  (UNCHANGED)
 * ============================================================
 *
 * Worker runs in process context.
 *
 * GPIO IRQ
 *     |
 *     v
 * schedule_work()
 *     |
 *     v
 * capture_worker()
 */

static void data_acquisition_capture_worker(
		struct work_struct *work)
{
	struct data_acquisition_dev *d;
	int ret;

	d = container_of(
		work,
		struct data_acquisition_dev,
		capture_work);


	mutex_lock(&d->lock);

	if (!d->trigger_pending) {

		mutex_unlock(&d->lock);

		return;
	}

	d->trigger_pending = false;


	if (d->state ==
	    DATA_ACQ_STATE_CAPTURING) {

		mutex_unlock(&d->lock);

		return;
	}


	d->bytes_ready = 0;

	d->state =
		DATA_ACQ_STATE_CAPTURING;

	mutex_unlock(&d->lock);


	/*
	 * Perform capture.
	 */
	ret = data_acquisition_do_capture(d);


	mutex_lock(&d->lock);

	if (ret) {

		d->state =
			DATA_ACQ_STATE_ERROR;

		pr_err(
			"data_acquisition: capture failed: %d\n",
			ret);

	} else {

		d->state =
			DATA_ACQ_STATE_READY;
	}

	mutex_unlock(&d->lock);


	/*
	 * Wake applications blocked in read().
	 */
	wake_up_interruptible(
		&d->readq);
}


/*
 * ============================================================
 * START ACQUISITION  (UNCHANGED)
 * ============================================================
 */

static int data_acquisition_start(
		struct data_acquisition_dev *d)
{
	mutex_lock(&d->lock);

	if (d->state ==
	    DATA_ACQ_STATE_CAPTURING) {

		mutex_unlock(&d->lock);

		return -EBUSY;
	}

	if (!d->cfg.blocks ||
	    !d->cfg.block_size) {

		mutex_unlock(&d->lock);

		return -EINVAL;
	}

	d->bytes_ready = 0;

	d->state =
		DATA_ACQ_STATE_CAPTURING;

	mutex_unlock(&d->lock);


	d->trigger_pending = true;

	schedule_work(
		&d->capture_work);

	return 0;
}


/*
 * ============================================================
 * IOCTL  (UNCHANGED)
 * ============================================================
 */

static long data_acquisition_ioctl(
		struct file *file,
		unsigned int cmd,
		unsigned long arg)
{
	struct data_acquisition_dev *d;
	struct data_acquisition_config cfg;
	struct data_acquisition_status status;

	d = file->private_data;


	switch (cmd) {

	case DATA_ACQ_SET_CONFIG:

		if (copy_from_user(
				&cfg,
				(void __user *)arg,
				sizeof(cfg))) {

			return -EFAULT;
		}


		if (!cfg.blocks ||
		    !cfg.block_size) {

			return -EINVAL;
		}


		if (cfg.block_size >
		    DATA_ACQ_MAX_BYTES) {

			return -EINVAL;
		}


		if (cfg.blocks >
		    DATA_ACQ_MAX_BYTES /
		    cfg.block_size) {

			return -EINVAL;
		}


		mutex_lock(&d->lock);

		if (d->state ==
		    DATA_ACQ_STATE_CAPTURING) {

			mutex_unlock(&d->lock);

			return -EBUSY;
		}


		d->cfg = cfg;

		d->bytes_ready = 0;

		d->state =
			DATA_ACQ_STATE_ARMED;

		mutex_unlock(&d->lock);

		return 0;


	case DATA_ACQ_START:

		return data_acquisition_start(d);


	case DATA_ACQ_GET_STATUS:

		mutex_lock(&d->lock);

		status.state =
			d->state;

		status.bytes_ready =
			(u32)d->bytes_ready;

		status.sequence =
			d->sequence;

		mutex_unlock(&d->lock);


		if (copy_to_user(
				(void __user *)arg,
				&status,
				sizeof(status))) {

			return -EFAULT;
		}

		return 0;


	case DATA_ACQ_RESET:

		mutex_lock(&d->lock);

		if (d->state ==
		    DATA_ACQ_STATE_CAPTURING) {

			mutex_unlock(&d->lock);

			return -EBUSY;
		}

		d->bytes_ready = 0;

		d->input_bytes = 0;

		d->state =
			DATA_ACQ_STATE_IDLE;

		/*
		 * Reset also turns LED OFF.
		 */
		gpiod_set_value_cansleep(
			d->led_gpio,
			0);

		mutex_unlock(&d->lock);

		return 0;


	default:

		return -ENOTTY;
	}
}


/*
 * ============================================================
 * WRITE  (NEW)
 * ============================================================
 *
 * Accepts data obtained from input.txt through the existing
 * USB data path. user_app.c reads input.txt in userspace and
 * writes the bytes here; the GPIO-button trigger above then
 * decides when that staged data becomes the next capture.
 */

static ssize_t data_acquisition_write(
		struct file *file,
		const char __user *user_buffer,
		size_t count,
		loff_t *ppos)
{
	struct data_acquisition_dev *d;

	d = file->private_data;

	if (count == 0) {

		pr_err(
			"data_acquisition: rejected empty input data write\n");

		return -EINVAL;
	}

	if (count > DATA_ACQ_MAX_BYTES) {

		pr_err(
			"data_acquisition: input data too large (%zu > %d)\n",
			count,
			DATA_ACQ_MAX_BYTES);

		return -EINVAL;
	}

	mutex_lock(&d->lock);

	if (d->state ==
	    DATA_ACQ_STATE_CAPTURING) {

		mutex_unlock(&d->lock);

		return -EBUSY;
	}

	if (copy_from_user(
			d->input_buffer,
			user_buffer,
			count)) {

		mutex_unlock(&d->lock);

		pr_err(
			"data_acquisition: copy_from_user failed for input data\n");

		return -EFAULT;
	}

	d->input_bytes = count;

	mutex_unlock(&d->lock);

	pr_info(
		"data_acquisition: USB data received via input.txt path, size=%zu bytes\n",
		count);

	return count;
}


/*
 * ============================================================
 * READ  (UNCHANGED)
 * ============================================================
 */

static ssize_t data_acquisition_read(
		struct file *file,
		char __user *user_buffer,
		size_t count,
		loff_t *ppos)
{
	struct data_acquisition_dev *d;
	size_t available;
	ssize_t ret;

	d = file->private_data;


	/*
	 * Non-blocking mode.
	 */
	if (file->f_flags & O_NONBLOCK) {

		if (READ_ONCE(d->state) !=
		    DATA_ACQ_STATE_READY) {

			return -EAGAIN;
		}
	}


	/*
	 * Blocking mode.
	 */
	else {

		ret = wait_event_interruptible(
			d->readq,

			READ_ONCE(d->state) ==
				DATA_ACQ_STATE_READY ||

			READ_ONCE(d->state) ==
				DATA_ACQ_STATE_ERROR
		);

		if (ret)
			return -ERESTARTSYS;
	}


	mutex_lock(&d->lock);


	if (d->state ==
	    DATA_ACQ_STATE_ERROR) {

		ret = -EIO;

		goto out;
	}


	/*
	 * Complete capture consumed.
	 */
	if (*ppos >= d->bytes_ready) {

		/*
		 * LED OFF.
		 */
		gpiod_set_value_cansleep(
			d->led_gpio,
			0);

		pr_info(
			"data_acquisition: GPIO LED OFF (capture fully read)\n");

		d->state =
			DATA_ACQ_STATE_IDLE;

		d->input_bytes = 0;

		ret = 0;

		goto out;
	}


	available =
		d->bytes_ready - *ppos;


	if (count > available)
		count = available;


	/*
	 * Kernel -> userspace.
	 */
	if (copy_to_user(
			user_buffer,
			d->buffer + *ppos,
			count)) {

		ret = -EFAULT;

		goto out;
	}


	*ppos += count;

	ret = count;


out:

	mutex_unlock(&d->lock);

	return ret;
}


/*
 * ============================================================
 * POLL  (UNCHANGED)
 * ============================================================
 */

static __poll_t data_acquisition_poll(
		struct file *file,
		struct poll_table_struct *wait)
{
	struct data_acquisition_dev *d;
	__poll_t mask = 0;

	d = file->private_data;

	poll_wait(
		file,
		&d->readq,
		wait);


	mutex_lock(&d->lock);

	if (d->state ==
	    DATA_ACQ_STATE_READY) {

		mask |= EPOLLIN;
		mask |= EPOLLRDNORM;
	}

	if (d->state ==
	    DATA_ACQ_STATE_ERROR) {

		mask |= EPOLLERR;
	}

	mutex_unlock(&d->lock);

	return mask;
}


/*
 * ============================================================
 * OPEN / RELEASE  (UNCHANGED)
 * ============================================================
 */

static int data_acquisition_open(
		struct inode *inode,
		struct file *file)
{
	struct data_acquisition_dev *d;

	d = container_of(
		inode->i_cdev,
		struct data_acquisition_dev,
		cdev);

	file->private_data = d;

	return 0;
}


static int data_acquisition_release(
		struct inode *inode,
		struct file *file)
{
	return 0;
}


/*
 * ============================================================
 * FILE OPERATIONS
 * ============================================================
 */

static const struct file_operations
data_acquisition_fops = {

	.owner =
		THIS_MODULE,

	.open =
		data_acquisition_open,

	.release =
		data_acquisition_release,

	.read =
		data_acquisition_read,

	.write =
		data_acquisition_write,

	.poll =
		data_acquisition_poll,

	.unlocked_ioctl =
		data_acquisition_ioctl,

	.llseek =
		default_llseek,
};


/*
 * ============================================================
 * PLATFORM DRIVER / GPIO  (UNCHANGED)
 * ============================================================
 */

static int data_acquisition_probe(
		struct platform_device *pdev)
{
	struct data_acquisition_dev *d;
	int ret;


	d = data_acq;

	/*
	 * GPIO descriptors are obtained from
	 * Device Tree:
	 *
	 * trigger-gpios
	 * status-led-gpios
	 */

	d->trigger_gpio =
		devm_gpiod_get(
			&pdev->dev,
			"trigger",
			GPIOD_IN);

	if (IS_ERR(d->trigger_gpio)) {

		ret = PTR_ERR(
			d->trigger_gpio);

		dev_err(
			&pdev->dev,
			"failed to get GPIO17: %d\n",
			ret);

		return ret;
	}


	d->led_gpio =
		devm_gpiod_get(
			&pdev->dev,
			"status-led",
			GPIOD_OUT_LOW);

	if (IS_ERR(d->led_gpio)) {

		ret = PTR_ERR(
			d->led_gpio);

		dev_err(
			&pdev->dev,
			"failed to get GPIO27: %d\n",
			ret);

		return ret;
	}


	/*
	 * Convert GPIO descriptor to IRQ.
	 */
	d->trigger_irq =
		gpiod_to_irq(
			d->trigger_gpio);

	if (d->trigger_irq < 0) {

		dev_err(
			&pdev->dev,
			"GPIO17 has no IRQ\n");

		return d->trigger_irq;
	}


	/*
	 * GPIO17:
	 *
	 * button released = HIGH
	 * button pressed  = LOW
	 *
	 * Therefore falling edge.
	 */
	ret =
		devm_request_irq(
			&pdev->dev,
			d->trigger_irq,
			data_acquisition_gpio_irq,
			IRQF_TRIGGER_FALLING,
			"data_acquisition_trigger",
			d);

	if (ret) {

		dev_err(
			&pdev->dev,
			"request_irq failed: %d\n",
			ret);

		return ret;
	}


	dev_info(
		&pdev->dev,
		"GPIO17 trigger IRQ=%d\n",
		d->trigger_irq);

	dev_info(
		&pdev->dev,
		"GPIO27 status LED configured\n");


	return 0;
}


static const struct of_device_id
data_acquisition_of_match[] = {

	{
		.compatible =
			"custom,data-acquisition"
	},

	{ }
};

MODULE_DEVICE_TABLE(
	of,
	data_acquisition_of_match);


static struct platform_driver
data_acquisition_platform_driver = {

	.probe =
		data_acquisition_probe,

	.driver = {

		.name =
			"data_acquisition",

		.of_match_table =
			data_acquisition_of_match,
	},
};


/*
 * ============================================================
 * MODULE INIT
 * ============================================================
 *
 * MODIFIED: allocates the additional input_buffer staging
 * area alongside the existing capture buffer. All chrdev /
 * class / platform-driver registration logic is unchanged.
 */

static int __init data_acquisition_init(void)
{
	int ret;


	data_acq =
		kzalloc(
			sizeof(*data_acq),
			GFP_KERNEL);

	if (!data_acq)
		return -ENOMEM;


	/*
	 * 1 MiB capture buffer.
	 */
	data_acq->buffer =
		kmalloc(
			DATA_ACQ_MAX_BYTES,
			GFP_KERNEL);

	if (!data_acq->buffer) {

		ret = -ENOMEM;

		goto err_free;
	}


	/*
	 * 1 MiB input staging buffer (data received via write(),
	 * i.e. the input.txt contents from the USB data path).
	 */
	data_acq->input_buffer =
		kmalloc(
			DATA_ACQ_MAX_BYTES,
			GFP_KERNEL);

	if (!data_acq->input_buffer) {

		ret = -ENOMEM;

		goto err_capture_buffer;
	}


	mutex_init(
		&data_acq->lock);

	init_waitqueue_head(
		&data_acq->readq);


	INIT_WORK(
		&data_acq->capture_work,
		data_acquisition_capture_worker);


	data_acq->state =
		DATA_ACQ_STATE_IDLE;


	/*
	 * Default:
	 *
	 * 4 blocks
	 * 512 bytes/block
	 *
	 * = 2048 bytes
	 *
	 * (Retained for DATA_ACQ_START / status compatibility.
	 * Actual capture length now comes from the data written
	 * via write(), not from this config.)
	 */
	data_acq->cfg.blocks = 4;

	data_acq->cfg.block_size = 512;

	data_acq->cfg.sample_rate = 1000000;

	data_acq->cfg.channel_mask = 1;


	/*
	 * Allocate character device.
	 */
	ret =
		alloc_chrdev_region(
			&data_acq_devt,
			0,
			1,
			DRIVER_NAME);

	if (ret)
		goto err_input_buffer;


	cdev_init(
		&data_acq->cdev,
		&data_acquisition_fops);

	data_acq->cdev.owner =
		THIS_MODULE;


	ret =
		cdev_add(
			&data_acq->cdev,
			data_acq_devt,
			1);

	if (ret)
		goto err_region;


	data_acq_class =
		class_create(
			DRIVER_NAME);

	if (IS_ERR(data_acq_class)) {

		ret =
			PTR_ERR(data_acq_class);

		goto err_cdev;
	}


	/*
	 * /dev/data_acquisition
	 */
	if (IS_ERR(device_create(
			data_acq_class,
			NULL,
			data_acq_devt,
			NULL,
			"data_acquisition"))) {

		ret = -ENODEV;

		goto err_class;
	}


	/*
	 * Register platform driver.
	 */
	ret =
		platform_driver_register(
			&data_acquisition_platform_driver);

	if (ret)
		goto err_device;


	pr_info(
		"data_acquisition: loaded\n");

	pr_info(
		"data_acquisition: /dev/data_acquisition\n");

	return 0;


err_device:

	device_destroy(
		data_acq_class,
		data_acq_devt);

err_class:

	class_destroy(
		data_acq_class);

err_cdev:

	cdev_del(
		&data_acq->cdev);

err_region:

	unregister_chrdev_region(
		data_acq_devt,
		1);

err_input_buffer:

	kfree(
		data_acq->input_buffer);

err_capture_buffer:

	kfree(
		data_acq->buffer);

err_free:

	kfree(data_acq);

	data_acq = NULL;

	return ret;
}


/*
 * ============================================================
 * MODULE EXIT
 * ============================================================
 *
 * MODIFIED: also frees input_buffer. Everything else unchanged.
 */

static void __exit data_acquisition_exit(void)
{
	if (!data_acq)
		return;


	platform_driver_unregister(
		&data_acquisition_platform_driver);


	cancel_work_sync(
		&data_acq->capture_work);


	device_destroy(
		data_acq_class,
		data_acq_devt);


	class_destroy(
		data_acq_class);


	cdev_del(
		&data_acq->cdev);


	unregister_chrdev_region(
		data_acq_devt,
		1);


	kfree(
		data_acq->input_buffer);


	kfree(
		data_acq->buffer);


	kfree(data_acq);

	data_acq = NULL;

	pr_info(
		"data_acquisition: unloaded\n");
}


module_init(data_acquisition_init);
module_exit(data_acquisition_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Samar");
MODULE_DESCRIPTION(
	"GPIO triggered data acquisition driver (input.txt -> capture -> NVMe file, GPIO LED status)");
