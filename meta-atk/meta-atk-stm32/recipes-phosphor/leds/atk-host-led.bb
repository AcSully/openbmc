SUMMARY = "ATK host power indicator with AW2013 hardware breathing"
LICENSE = "CLOSED"
COMPATIBLE_MACHINE = "^atk-stm32mp257d$"
SRC_URI = "file://atk-host-led file://atk-host-led.service"
S = "${UNPACKDIR}"

inherit systemd
SYSTEMD_SERVICE:${PN} = "atk-host-led.service"
RDEPENDS:${PN} += "bash dbus-tools systemd"

do_install() {
    install -D -m 0755 ${UNPACKDIR}/atk-host-led ${D}${bindir}/atk-host-led
    install -D -m 0644 ${UNPACKDIR}/atk-host-led.service ${D}${systemd_system_unitdir}/atk-host-led.service
}
