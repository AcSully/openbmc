SUMMARY = "STM32MP257DAK3 early Ethernet and static management network"
LICENSE = "CLOSED"
COMPATIBLE_MACHINE = "^atk-stm32mp257d$"
PACKAGE_ARCH = "${MACHINE_ARCH}"

SRC_URI = "file://stm32-ethernet.service file://00-00-static-eth1.network file://00-00-reserved-eth0.network file://20-atk-wait-online.conf file://30-atk-management.conf"
S = "${UNPACKDIR}"

inherit systemd
SYSTEMD_SERVICE:${PN} = "stm32-ethernet.service"
SYSTEMD_AUTO_ENABLE:${PN} = "enable"
RDEPENDS:${PN} += "kmod kernel-module-dwmac-stm32"

do_install() {
    install -d ${D}${systemd_system_unitdir}
    sed 's|@SBINDIR@|${sbindir}|g' ${UNPACKDIR}/stm32-ethernet.service > ${D}${systemd_system_unitdir}/stm32-ethernet.service
    chmod 0644 ${D}${systemd_system_unitdir}/stm32-ethernet.service
    install -d ${D}${sysconfdir}/systemd/network
    install -m 0644 ${UNPACKDIR}/00-00-static-eth1.network ${D}${sysconfdir}/systemd/network/
    install -m 0644 ${UNPACKDIR}/00-00-reserved-eth0.network ${D}${sysconfdir}/systemd/network/
    install -d ${D}${systemd_system_unitdir}/systemd-networkd-wait-online.service.d
    sed 's|@SYSTEMD_DIR@|${systemd_unitdir}|g' ${UNPACKDIR}/20-atk-wait-online.conf > \
        ${D}${systemd_system_unitdir}/systemd-networkd-wait-online.service.d/20-atk-wait-online.conf
    for socket in dropbear obmc-console-ssh bmcweb; do
        install -D -m 0644 ${UNPACKDIR}/30-atk-management.conf \
            ${D}${systemd_system_unitdir}/$socket.socket.d/30-atk-management.conf
    done
}
FILES:${PN} += "${systemd_system_unitdir}/*.socket.d/30-atk-management.conf"
FILES:${PN} += "${systemd_system_unitdir}/systemd-networkd-wait-online.service.d/20-atk-wait-online.conf"
CONFFILES:${PN} += "${sysconfdir}/systemd/network/00-00-static-eth1.network ${sysconfdir}/systemd/network/00-00-reserved-eth0.network"
