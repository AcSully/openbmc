SUMMARY = "Official Node.js binaries for native WebUI builds"
HOMEPAGE = "https://nodejs.org/"
LICENSE = "MIT & ISC & BSD-2-Clause & BSD-3-Clause & Artistic-2.0 & Apache-2.0"
LIC_FILES_CHKSUM = "file://LICENSE;md5=da350b022352bee62fe22feb6ad681c8"

SRC_URI = "https://nodejs.org/dist/v${PV}/node-v${PV}-linux-x64.tar.xz"
SRC_URI[sha256sum] = "69b09dba5c8dcb05c4e4273a4340db1005abeafe3927efda2bc5b249e80437ec"
S = "${WORKDIR}/node-v${PV}-linux-x64"

inherit native

COMPATIBLE_HOST = "^x86_64-linux$"
PROVIDES += "nodejs-native"

do_configure[noexec] = "1"
do_compile[noexec] = "1"

do_install() {
    # Keep the relative links from bin/ to lib/node_modules/ intact.
    install -d ${D}${bindir} ${D}${libdir} ${D}${includedir}
    cp -a ${S}/bin/. ${D}${bindir}/
    cp -a ${S}/lib/node_modules ${D}${libdir}/
    cp -a ${S}/include/node ${D}${includedir}/
}
