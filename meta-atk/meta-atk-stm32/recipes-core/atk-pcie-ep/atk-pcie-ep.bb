SUMMARY = "ATK STM32 PCIe endpoint initialization"
LICENSE = "CLOSED"
COMPATIBLE_MACHINE = "^atk-stm32mp257d$"
PACKAGE_ARCH = "${MACHINE_ARCH}"
SRC_URI = "file://atk-pcie-ep file://atk-pcie-ep.service file://atk-pcie-epf-test file://atk-vga-preview file://atk-vga-preview.service file://atk-vga-kvm.service"
S = "${UNPACKDIR}"
SRC_URI:append = " file://atk-vga-jpeg.c"
SRC_URI:append = " file://atk-kvm-hid file://atk-kvm-hid.service"

do_compile() {
    if [ "${ATK_PCIE_EPF_VGA}" = "1" ]; then
        ${CC} ${CPPFLAGS} ${CFLAGS} ${S}/atk-vga-jpeg.c ${LDFLAGS} -o atk-vga-jpeg
    fi
}

inherit systemd
SYSTEMD_SERVICE:${PN} = "atk-pcie-ep.service ${@oe.utils.conditional('ATK_PCIE_EPF_VGA', '1', 'atk-vga-preview.service atk-vga-kvm.service', '', d)}"
SYSTEMD_AUTO_ENABLE:${PN} = "enable"
SYSTEMD_SERVICE:${PN}:append = " ${@oe.utils.conditional('ATK_PCIE_EPF_VGA', '1', 'atk-kvm-hid.service', '', d)}"
RDEPENDS:${PN} = "kmod libgpiod-tools kernel-module-phy-stm32-combophy kernel-module-pcie-stm32-ep"

ATK_TEST_DEPS = "${@oe.utils.conditional('ATK_PCIE_EPF_TEST', '1', 'kernel-module-pci-epf-test', '', d)}"
RDEPENDS:${PN}:append = " ${@oe.utils.conditional('ATK_PCIE_EPF_VGA', '1', 'pci-epf-atk-vga kernel-module-hantro-vpu python3-core python3-io', d.getVar('ATK_TEST_DEPS'), d)}"

do_install() {
    if [ "${ATK_PCIE_EPF_VGA}" = "1" ]; then
        install -D -m 0755 ${UNPACKDIR}/atk-kvm-hid ${D}${bindir}/atk-kvm-hid
        install -D -m 0644 ${UNPACKDIR}/atk-kvm-hid.service ${D}${systemd_system_unitdir}/atk-kvm-hid.service
        install -D -m 0755 ${B}/atk-vga-jpeg ${D}${bindir}/atk-vga-jpeg
        install -D -m 0755 ${UNPACKDIR}/atk-pcie-epf-test ${D}${bindir}/atk-pcie-epf-vga
        install -D -m 0755 ${UNPACKDIR}/atk-vga-preview ${D}${bindir}/atk-vga-preview
        install -D -m 0644 ${UNPACKDIR}/atk-vga-preview.service ${D}${systemd_system_unitdir}/atk-vga-preview.service
        install -D -m 0644 ${UNPACKDIR}/atk-vga-kvm.service ${D}${systemd_system_unitdir}/atk-vga-kvm.service
    elif [ "${ATK_PCIE_EPF_TEST}" = "1" ]; then
        install -D -m 0755 ${UNPACKDIR}/atk-pcie-epf-test ${D}${bindir}/atk-pcie-epf-test
    fi
    install -D -m 0755 ${UNPACKDIR}/atk-pcie-ep ${D}${bindir}/atk-pcie-ep
    install -D -m 0644 ${UNPACKDIR}/atk-pcie-ep.service ${D}${systemd_system_unitdir}/atk-pcie-ep.service
}
