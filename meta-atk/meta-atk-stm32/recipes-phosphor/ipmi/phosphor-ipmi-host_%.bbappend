FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"
SRC_URI:append:atk-stm32mp257d = " file://static-fru.patch"
