#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <errno.h>
#include <string.h>
#include <time.h>

#include "data_acquisition.h"

#define OUTPUT_FILE "/mnt/nvme/capture.bin"

/*
 * input.txt lives on the USB pendrive (sda1, vfat), mounted at
 * /media/rasp/6638-88E3. Update this path if the drive's mount
 * point/label changes (vfat auto-mount labels can vary).
 */
#define INPUT_FILE  "/media/rasp/6638-88E3/input.txt"
#define READ_BUFFER_SIZE 4096

static void delay_seconds(unsigned int sec)
{
	struct timespec ts;

	ts.tv_sec = sec;
	ts.tv_nsec = 0;

	while (nanosleep(&ts, NULL) < 0) {

		if (errno == EINTR)
			continue;

		break;
	}
}

/*
 * ============================================================
 * SEND input.txt TO THE DRIVER
 * ============================================================
 *
 * This represents "USB device / existing USB driver -> read
 * data from input.txt". There is no existing USB driver in
 * this project, so this function performs the userspace side
 * of that step: it reads input.txt and hands the bytes to the
 * data_acquisition driver via write(), where the driver stages
 * them until the GPIO17 trigger fires.
 */
static int send_input_file_to_driver(int fd)
{
	int in_fd;
	uint8_t *input_data;
	ssize_t in_ret;
	size_t input_len = 0;
	int rc = -1;

	input_data = malloc(DATA_ACQ_MAX_BYTES);

	if (!input_data) {

		perror("malloc input_data");

		return -1;
	}

	in_fd = open(INPUT_FILE, O_RDONLY);

	if (in_fd < 0) {

		perror("open input.txt");

		free(input_data);

		return -1;
	}

	printf("\n");
	printf("Reading data from USB path: %s\n", INPUT_FILE);

	while (input_len < DATA_ACQ_MAX_BYTES) {

		in_ret = read(in_fd,
			      input_data + input_len,
			      DATA_ACQ_MAX_BYTES - input_len);

		if (in_ret < 0) {

			if (errno == EINTR)
				continue;

			perror("read input.txt");

			goto out;
		}

		if (in_ret == 0)
			break;

		input_len += (size_t)in_ret;
	}

	if (input_len == 0) {

		fprintf(stderr, "input.txt is empty\n");

		goto out;
	}

	printf("USB data received: %zu bytes\n", input_len);

	{
		size_t off = 0;

		while (off < input_len) {

			ssize_t w;

			w = write(fd,
				  input_data + off,
				  input_len - off);

			if (w < 0) {

				if (errno == EINTR)
					continue;

				perror("write input data to driver");

				goto out;
			}

			off += (size_t)w;
		}
	}

	printf("Input data delivered to data_acquisition driver (%zu bytes)\n",
	       input_len);

	rc = 0;

out:
	close(in_fd);

	free(input_data);

	return rc;
}

static void display_file_contents(void)
{
	int file_fd;
	char buffer[READ_BUFFER_SIZE + 1];
	ssize_t ret;
	size_t total = 0;

	printf("\n");
	printf("========================================\n");
	printf("       READING DATA BACK FROM NVMe\n");
	printf("========================================\n");
	printf("NVMe read started\n");

	/*
	 * Re-open the file AFTER acquisition
	 * and NVMe write has completed.
	 */
	file_fd = open(OUTPUT_FILE, O_RDONLY);

	if (file_fd < 0) {

		perror("open capture file for reading");

		return;
	}

	printf("File : %s\n", OUTPUT_FILE);
	printf("\n");
	printf("File contents:\n");
	printf("----------------------------------------\n");

	while (1) {

		ret = read(file_fd,
			   buffer,
			   READ_BUFFER_SIZE);

		if (ret < 0) {

			if (errno == EINTR)
				continue;

			perror("read capture file");

			close(file_fd);

			return;
		}

		if (ret == 0)
			break;

		/*
		 * Add NULL terminator so that
		 * printf("%s") is safe.
		 */
		buffer[ret] = '\0';

		printf("%s", buffer);

		total += ret;
	}

	printf("\n");
	printf("----------------------------------------\n");
	printf("File read complete\n");
	printf("NVMe read completed\n");
	printf("Bytes read from NVMe : %zu\n", total);
	printf("----------------------------------------\n");

	close(file_fd);
}

int main(void)
{
	int fd;
	int out_fd;

	struct data_acquisition_config cfg;

	uint8_t buffer[READ_BUFFER_SIZE];

	ssize_t ret;

	size_t total = 0;

	printf("\n");
	printf("========================================\n");
	printf("      DATA ACQUISITION APPLICATION\n");
	printf("========================================\n");

	/*
	 * Open driver.
	 */
	fd = open(DATA_ACQ_DEVICE, O_RDWR);

	if (fd < 0) {

		perror("open data_acquisition");

		return 1;
	}

	printf("\n");
	printf("Driver opened: %s\n",
	       DATA_ACQ_DEVICE);

	/*
	 * Read input.txt and deliver it to the driver.
	 *
	 * This is the "USB device -> input.txt -> data
	 * acquisition driver" step.
	 */
	if (send_input_file_to_driver(fd) < 0) {

		close(fd);

		return 1;
	}

	/*
	 * Configure acquisition (retained for status/compat;
	 * capture length is now determined by the data written
	 * above, not by this config).
	 */
	memset(&cfg, 0, sizeof(cfg));

	cfg.blocks = 4;
	cfg.block_size = 512;
	cfg.sample_rate = 1000000;
	cfg.channel_mask = 1;

	if (ioctl(fd,
		  DATA_ACQ_SET_CONFIG,
		  &cfg) < 0) {

		perror("DATA_ACQ_SET_CONFIG");

		close(fd);

		return 1;
	}

	printf("\n");
	printf("Acquisition configured\n");

	/*
	 * Open NVMe output file.
	 */
	out_fd = open(OUTPUT_FILE,
		      O_WRONLY |
		      O_CREAT |
		      O_TRUNC,
		      0644);

	if (out_fd < 0) {

		perror("open output file");

		close(fd);

		return 1;
	}

	printf("\n");
	printf("NVMe output file:\n");
	printf("%s\n", OUTPUT_FILE);

	printf("\n");
	printf("----------------------------------------\n");
	printf("Waiting for GPIO17 switch...\n");
	printf("Press the switch to start acquisition.\n");
	printf("----------------------------------------\n");

	/*
	 * GPIO17:
	 *
	 *       PRESS
	 *         |
	 *         v
	 *       IRQ
	 *         |
	 *         v
	 * GPIO27 LED ON
	 *         |
	 *         v
	 * Capture (of the input.txt data delivered above)
	 *         |
	 *         v
	 * Driver READY
	 *         |
	 *         v
	 * read()
	 *
	 * The capture can be larger than one READ_BUFFER_SIZE
	 * chunk, so read() is looped here until it returns 0,
	 * at which point the driver has already turned the LED
	 * off internally (see data_acquisition_read()).
	 */
	printf("\n");
	printf("Writing data to NVMe...\n");
	printf("NVMe write started\n");

	while (1) {

		ret = read(fd,
			   buffer,
			   sizeof(buffer));

		if (ret < 0) {

			if (errno == EINTR)
				continue;

			perror("read driver");

			close(out_fd);
			close(fd);

			return 1;
		}

		if (ret == 0) {

			printf("\n");
			printf("========================================\n");
			printf("CAPTURE READ COMPLETE\n");
			printf("========================================\n");

			printf("LED GPIO27 = OFF\n");

			break;
		}

		if (total == 0) {

			printf("\n");
			printf("LED GPIO27 = ON\n");
			printf("Data is being stored in NVMe...\n");
		}

		/*
		 * Write this chunk to NVMe.
		 */
		{
			size_t offset = 0;

			while (offset < (size_t)ret) {

				ssize_t written;

				written = write(out_fd,
						buffer + offset,
						ret - offset);

				if (written < 0) {

					if (errno == EINTR)
						continue;

					perror("write NVMe file");

					close(out_fd);
					close(fd);

					return 1;
				}

				if (written == 0) {

					fprintf(stderr,
						"write returned 0\n");

					close(out_fd);
					close(fd);

					return 1;
				}

				offset += written;
			}
		}

		total += ret;
	}

	/*
	 * Flush data to filesystem/storage.
	 */
	if (fsync(out_fd) < 0) {

		perror("fsync");

		close(out_fd);
		close(fd);

		return 1;
	}

	printf("NVMe write complete\n");
	printf("NVMe write completed\n");
	printf("Total written: %zu bytes\n",
	       total);

	/*
	 * Let the LED-off state be visible before moving on.
	 */
	delay_seconds(1);

	/*
	 * Close NVMe output file.
	 */
	close(out_fd);

	/*
	 * Close driver.
	 */
	close(fd);

	printf("\n");
	printf("NVMe file closed.\n");

	/*
	 * =====================================================
	 * NOW READ THE FILE BACK
	 * =====================================================
	 *
	 * This is a completely separate operation.
	 *
	 * Acquisition:
	 *
	 * input.txt
	 *    |
	 *    v
	 * Driver (GPIO17 trigger)
	 *    |
	 *    v
	 * user_app
	 *    |
	 *    v
	 * NVMe file
	 *
	 * Then:
	 *
	 * NVMe file
	 *    |
	 *    v
	 * user_app
	 *    |
	 *    v
	 * Display
	 */
	display_file_contents();

	printf("\n");
	printf("========================================\n");
	printf("DATA ACQUISITION FINISHED\n");
	printf("========================================\n");

	printf("Output file : %s\n",
	       OUTPUT_FILE);

	printf("Total bytes : %zu\n",
	       total);

	printf("========================================\n");

	return 0;
}
