# Name of module
obj-m := flatpack_kmod.o

# Kernel directory (default to running kernel)
KDIR ?= /lib/modules/$(shell uname -r)/build

# Current directory
PWD := $(shell pwd)

# Default target builds in this directory
all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

# Build inside ./build directory (out-of-tree), auto-create folder
build:
	mkdir -p build
	$(MAKE) -C $(KDIR) M=$(PWD) O=$(PWD)/build modules

# Clean in-tree
clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean

# Clean out-of-tree
clean-build:
	$(MAKE) -C $(KDIR) M=$(PWD) O=$(PWD)/build clean
	rm -rf build
