# Copied from ST OpenSTLinux meta-st-openstlinux resize-helper recipe.
SUMMARY = "Tools for resizing the file system on first boot"
SECTION = "devel"

LICENSE = "GPL-2.0-or-later"
LIC_FILES_CHKSUM = "file://${COREBASE}/meta/files/common-licenses/GPL-2.0-or-later;md5=fed54355545ffd980b814dab4a3b312c"

RDEPENDS:${PN} += "e2fsprogs-resize2fs"

SRC_URI = " \
    file://resize-helper.service \
    file://resize-helper \
    file://resize-helper.sh.in \
"

S = "${UNPACKDIR}"

START_RESIZE_HELPER_SERVICE ?= "1"

inherit systemd update-rc.d

SYSTEMD_SERVICE:${PN} = "resize-helper.service"
SYSTEMD_AUTO_ENABLE:${PN} = "${@bb.utils.contains('START_RESIZE_HELPER_SERVICE', '1', 'enable', 'disable', d)}"

INITSCRIPT_NAME = "resize-helper.sh"
INITSCRIPT_PARAMS = "start 22 5 3 ."

do_install() {
    install -d ${D}${systemd_unitdir}/system ${D}${base_sbindir}
    install -m 0644 ${UNPACKDIR}/resize-helper.service ${D}${systemd_unitdir}/system/
    install -m 0755 ${UNPACKDIR}/resize-helper ${D}${base_sbindir}/

    install -d ${D}${sysconfdir}/init.d
    install -m 0755 ${UNPACKDIR}/resize-helper.sh.in ${D}${sysconfdir}/init.d/resize-helper.sh
    sed -i -e "s:@sbindir@:${base_sbindir}:; s:@sysconfdir@:${sysconfdir}:" \
        ${D}${sysconfdir}/init.d/resize-helper.sh

    if [ "${START_RESIZE_HELPER_SERVICE}" = "0" ]; then
        rm ${D}${sysconfdir}/init.d/resize-helper.sh
        printf '#!/bin/sh\n' > ${D}${sysconfdir}/init.d/resize-helper.sh
        chmod 0755 ${D}${sysconfdir}/init.d/resize-helper.sh
    fi
}
