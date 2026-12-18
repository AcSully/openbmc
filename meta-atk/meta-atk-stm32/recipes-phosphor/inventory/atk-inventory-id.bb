SUMMARY = "Populate missing ATK inventory serial numbers from the STM32 UID"
LICENSE = "CLOSED"
COMPATIBLE_MACHINE = "^atk-stm32mp257d$"
SRC_URI = "file://atk-inventory-id file://atk-inventory-id.service"
S = "${UNPACKDIR}"

inherit systemd
SYSTEMD_SERVICE:${PN} = "atk-inventory-id.service"
RDEPENDS:${PN} += "systemd"

do_install() {
    install -D -m 0755 ${UNPACKDIR}/atk-inventory-id ${D}${bindir}/atk-inventory-id
    install -D -m 0644 ${UNPACKDIR}/atk-inventory-id.service ${D}${systemd_system_unitdir}/atk-inventory-id.service
}
