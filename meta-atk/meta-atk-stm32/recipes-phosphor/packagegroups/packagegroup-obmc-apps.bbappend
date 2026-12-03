# lrzsz is a serial ZMODEM/XMODEM transfer utility, not a runtime requirement
# of the ATK BMC. Keep the shared OpenBMC devtools group unchanged for other boards.
RDEPENDS:${PN}-devtools:remove:atk-stm32mp257d = "lrzsz"
