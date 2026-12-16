SUMMARY = "UART SMP firmware uploader for external ATK MCU devices"
DESCRIPTION = "A reusable MCUmgr SMP-over-UART uploader with a pluggable bootloader adapter interface."
LICENSE = "Apache-2.0"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/Apache-2.0;md5=89aea4e17d99a7cacdbeed46a0096b10"

SRC_URI = " \
    file://atk-mcu-update \
    file://atk_mcu_updater \
    file://README.md \
    file://MCU_PROTOCOL_CN.md \
"

S = "${UNPACKDIR}"

inherit python3-dir

RDEPENDS:${PN} += " \
    python3-core \
    python3-json \
    python3-cbor2 \
    python3-pyserial \
"

do_install() {
    install -d ${D}${bindir} ${D}${PYTHON_SITEPACKAGES_DIR}/atk_mcu_updater \
        ${D}${docdir}/${PN}
    install -m 0755 ${UNPACKDIR}/atk-mcu-update ${D}${bindir}/atk-mcu-update
    install -m 0644 ${UNPACKDIR}/atk_mcu_updater/*.py \
        ${D}${PYTHON_SITEPACKAGES_DIR}/atk_mcu_updater/
    install -m 0644 ${UNPACKDIR}/README.md ${D}${docdir}/${PN}/README.md
    install -m 0644 ${UNPACKDIR}/MCU_PROTOCOL_CN.md ${D}${docdir}/${PN}/MCU_PROTOCOL_CN.md
}

FILES:${PN} += " \
    ${bindir}/atk-mcu-update \
    ${PYTHON_SITEPACKAGES_DIR}/atk_mcu_updater \
"
