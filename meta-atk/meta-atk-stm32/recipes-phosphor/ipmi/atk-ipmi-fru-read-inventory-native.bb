SUMMARY = "Static IPMI FRU inventory map for ATK STM32MP257D"
LICENSE = "CLOSED"
PROVIDES += "virtual/phosphor-ipmi-fru-read-inventory"
SRC_URI = "file://atk-fru.yaml"
S = "${UNPACKDIR}"

inherit phosphor-ipmi-host native

do_install() {
    install -D -m 0644 ${UNPACKDIR}/atk-fru.yaml ${D}${config_datadir}/config.yaml
}
