SUMMARY = "ATK PCIe framebuffer endpoint for Bochs MMIO compatibility tests"
LICENSE = "GPL-2.0-only"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/GPL-2.0-only;md5=801f80980d171dd6425610833a22dbe6"
COMPATIBLE_MACHINE = "^atk-stm32mp257d$"
inherit module
EXTRA_OEMAKE += "ATK_LEGACY_VGA=${ATK_LEGACY_VGA_ACTIVE}"
SRC_URI = "file://Makefile file://pci-epf-atk-vga.c"
S = "${UNPACKDIR}"
