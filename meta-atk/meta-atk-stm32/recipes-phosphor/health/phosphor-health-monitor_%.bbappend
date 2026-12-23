# The writable eMMC filesystem is mounted directly at / on the ATK board.
FILESEXTRAPATHS:prepend := "${THISDIR}/files:"
SRC_URI:append:atk-stm32mp257d = " file://bmc_health_config.json file://10-inventory-order.conf"

do_install:append:atk-stm32mp257d() {
    install -D -m 0644 ${UNPACKDIR}/10-inventory-order.conf \
        ${D}${systemd_system_unitdir}/phosphor-health-monitor.service.d/10-inventory-order.conf
}
FILES:${PN}:append:atk-stm32mp257d = " ${systemd_system_unitdir}/phosphor-health-monitor.service.d/10-inventory-order.conf"
