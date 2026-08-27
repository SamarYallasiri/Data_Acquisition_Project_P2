# SPDX-License-Identifier: GPL-2.0

obj-m += data_acquisition.o

# Override KDIR to point at your Raspberry Pi kernel build tree
# when cross-compiling, e.g.:
#   make KDIR=/path/to/linux ARCH=arm64 \
#        CROSS_COMPILE=aarch64-linux-gnu-
KDIR ?= /lib/modules/$(shell uname -r)/build
PWD  := $(shell pwd)

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean

modules_install:
	$(MAKE) -C $(KDIR) M=$(PWD) modules_install

.PHONY: all clean modules_install
