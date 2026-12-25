SUMMARY = "Empty LED group configuration for qemuarm64 OpenBMC CI"
LICENSE = "CLOSED"

COMPATIBLE_MACHINE = "^qemuarm64$"

FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"
SRC_URI = "file://led-group-config.json"
S = "${UNPACKDIR}"

inherit allarch

do_install() {
    install -D -m 0644 ${UNPACKDIR}/led-group-config.json \
        ${D}${datadir}/phosphor-led-manager/led-group-config.json
}

FILES:${PN} = "${datadir}/phosphor-led-manager/led-group-config.json"
