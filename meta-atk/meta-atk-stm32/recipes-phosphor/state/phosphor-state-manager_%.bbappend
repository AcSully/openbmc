# This standalone board has no /org/openbmc/control/power0 provider.
# Skip the boot-time chassis reset check until host power sensing is wired up.
SYSTEMD_LINK:${PN}-obmc-targets:remove:atk-stm32mp257d = "../obmc-chassis-powerreset@.target:multi-user.target.wants/obmc-chassis-powerreset@0.target"
