SUMMARY = "ATK STM32MP257D inventory data"
DESCRIPTION = "Static inventory identity for the ATK STM32MP257D platform"
LICENSE = "Apache-2.0"
LIC_FILES_CHKSUM = "file://${COREBASE}/meta/files/common-licenses/Apache-2.0;md5=89aea4e17d99a7cacdbeed46a0096b10"

PROVIDES += "virtual/obmc-inventory-data"

SRC_URI = "file://atk-inventory.yaml \
           file://associations.json \
           "
S = "${WORKDIR}/sources"
UNPACKDIR = "${S}"

inherit allarch phosphor-inventory-manager

do_install() {
    install -D -m 0644 ${UNPACKDIR}/atk-inventory.yaml \
        ${D}${rules_datadir}/atk-inventory.yaml
    install -D -m 0644 ${UNPACKDIR}/associations.json \
        ${D}${datadir}/phosphor-inventory-manager/associations.json
}

FILES:${PN} += "${rules_datadir}/atk-inventory.yaml \
                ${datadir}/phosphor-inventory-manager/associations.json \
                "
