# Makefile for Linux Kernel Modules
# Linux Kernel Version: 6.17

# Kernel build directory
KDIR := /lib/modules/$(shell uname -r)/build
PWD := $(shell pwd)

# Module object files
obj-m := claude-4-7-module.o
obj-m += doubao-module.o
obj-m += glm5-module.o
obj-m += gpt5-module.o
obj-m += joycode-module.o
obj-m += kimi-module.o

# Default target - build all modules
all: modules

# Build modules
modules:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

# Clean build artifacts
clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean

# Install modules
install:
	$(MAKE) -C $(KDIR) M=$(PWD) modules_install

# Build individual module
claude-4-7-module.ko:
	$(MAKE) -C $(KDIR) M=$(PWD) claude-4-7-module.ko

doubao-module.ko:
	$(MAKE) -C $(KDIR) M=$(PWD) doubao-module.ko

glm5-module.ko:
	$(MAKE) -C $(KDIR) M=$(PWD) glm5-module.ko

gpt5-module.ko:
	$(MAKE) -C $(KDIR) M=$(PWD) gpt5-module.ko

joycode-module.ko:
	$(MAKE) -C $(KDIR) M=$(PWD) joycode-module.ko

kimi-module.ko:
	$(MAKE) -C $(KDIR) M=$(PWD) kimi-module.ko

.PHONY: all modules clean install