SUMMARY = "STM32MP257DAK3 CubeMX device tree snapshot"
LICENSE = "GPL-2.0-only & BSD-3-Clause"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/GPL-2.0-only;md5=801f80980d171dd6425610833a22dbe6 file://${COMMON_LICENSE_DIR}/BSD-3-Clause;md5=550794465ba0ec5312d6919e203a55f9"
COMPATIBLE_MACHINE = "^atk-stm32mp257d$"
PACKAGE_ARCH = "${MACHINE_ARCH}"
FILESEXTRAPATHS:prepend := "${ATK_LAYERDIR}:"
SRC_URI = "file://mx"
S = "${UNPACKDIR}/mx"
inherit nopackages
do_configure[cleandirs] = "${STAGING_EXTDT_DIR}"
do_configure() {
    cp -R --no-preserve=ownership ${S}/. ${STAGING_EXTDT_DIR}/
}
do_compile[noexec] = "1"
do_install[noexec] = "1"

SRC_URI:append = " ${@oe.utils.conditional('ATK_PCIE_EP', '1', 'file://enable-atk-pcie-ep.patch', '', d)}"

# CubeMX exports CRLF files. Normalize only the patch targets in S.
python do_patch:prepend() {
    if d.getVar("ATK_PCIE_EP") == "1":
        from pathlib import Path
        root = Path(d.getVar("S")) / "CA35/DeviceTree/STM32MP257DAK3"
        for component in ("kernel", "u-boot", "optee-os"):
            suffix = "-rif.dtsi" if component == "optee-os" else ".dts"
            src = root / component / ("stm32mp257d-stm32mp257dak3-mx" + suffix)
            src.write_bytes(src.read_bytes().replace(b"\r\n", b"\n"))
}
