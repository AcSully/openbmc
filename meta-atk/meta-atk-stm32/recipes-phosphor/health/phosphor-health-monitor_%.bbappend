# The writable eMMC filesystem is mounted directly at / on the ATK board.
FILESEXTRAPATHS:prepend := "${THISDIR}/files:"
SRC_URI:append:atk-stm32mp257d = " file://bmc_health_config.json"
