FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"

SRC_URI += "file://fw_env.config"

# Supply U-Boot's compiled default environment so fw_setenv can initialize a
# blank u-boot-env partition on first power-on.
RDEPENDS:${PN}:append:atk-stm32mp257d = " u-boot-stm32mp-env"

do_install() {
	install -d ${D}${sysconfdir}
	install -m 0644 ${UNPACKDIR}/fw_env.config ${D}${sysconfdir}/fw_env.config
}
