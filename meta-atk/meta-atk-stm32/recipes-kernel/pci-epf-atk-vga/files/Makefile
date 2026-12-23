obj-m := pci-epf-atk-vga.o
ifeq ($(ATK_LEGACY_VGA),1)
ccflags-y += -DATK_LEGACY_VGA
endif

all:
	$(MAKE) -C $(KERNEL_SRC) M=$(CURDIR) modules

clean:
	$(MAKE) -C $(KERNEL_SRC) M=$(CURDIR) clean

modules_install:
	$(MAKE) -C $(KERNEL_SRC) M=$(CURDIR) modules_install
