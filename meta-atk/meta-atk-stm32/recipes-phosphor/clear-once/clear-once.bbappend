# STM32MP libubootenv installs fw_setenv in bindir. Keep both upstream calls.
do_install:append:atk-stm32mp257d() {
    sed -i 's|^ExecStart=/sbin/fw_setenv |ExecStart=${bindir}/fw_setenv |' \
        ${D}${systemd_system_unitdir}/clear-once.service
}
