SUMMARY = "ATK AW2013 BMC fault indicator"
LICENSE = "CLOSED"
COMPATIBLE_MACHINE = "^atk-stm32mp257d$"
SRC_URI = "file://atk-fault-led file://atk-fault-led.service"
S = "${UNPACKDIR}"

inherit systemd
SYSTEMD_SERVICE:${PN} = "atk-fault-led.service"
RDEPENDS:${PN} += "python3-core python3-json dbus-tools systemd phosphor-health-monitor"

do_install() {
    install -D -m 0755 ${UNPACKDIR}/atk-fault-led ${D}${bindir}/atk-fault-led
    install -D -m 0644 ${UNPACKDIR}/atk-fault-led.service ${D}${systemd_system_unitdir}/atk-fault-led.service
}
