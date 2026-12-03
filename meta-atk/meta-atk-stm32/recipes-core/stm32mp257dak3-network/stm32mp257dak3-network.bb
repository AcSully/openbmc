SUMMARY = "STM32MP257DAK3 early Ethernet and static management network"
LICENSE = "CLOSED"
COMPATIBLE_MACHINE = "^atk-stm32mp257d$"
PACKAGE_ARCH = "${MACHINE_ARCH}"

SRC_URI = "file://stm32-ethernet.service file://00-00-static-eth1.network file://10-optional.conf"
S = "${UNPACKDIR}"

inherit systemd
SYSTEMD_SERVICE:${PN} = "stm32-ethernet.service"
SYSTEMD_AUTO_ENABLE:${PN} = "enable"
RDEPENDS:${PN} += "kmod kernel-module-dwmac-stm32"

do_install() {
    install -d ${D}${systemd_system_unitdir}
    sed 's|@SBINDIR@|${sbindir}|g' ${UNPACKDIR}/stm32-ethernet.service > ${D}${systemd_system_unitdir}/stm32-ethernet.service
    chmod 0644 ${D}${systemd_system_unitdir}/stm32-ethernet.service
    install -d ${D}${sysconfdir}/systemd/network/00-bmc-eth0.network.d
    install -m 0644 ${UNPACKDIR}/00-00-static-eth1.network ${D}${sysconfdir}/systemd/network/
    install -m 0644 ${UNPACKDIR}/10-optional.conf ${D}${sysconfdir}/systemd/network/00-bmc-eth0.network.d/
}
CONFFILES:${PN} += "${sysconfdir}/systemd/network/00-00-static-eth1.network ${sysconfdir}/systemd/network/00-bmc-eth0.network.d/10-optional.conf"
