# Configure recipe for CubeMX
inherit cubemx-stm32mp

FILESEXTRAPATHS:prepend := "${THISDIR}/linux-stm32mp:"

LINUX_VERSION = "6.6"
LINUX_SUBVERSION = ".129"
LINUX_TARBASE = "linux-${LINUX_VERSION}${LINUX_SUBVERSION}"

# Use the ST-specific defconfig instead of the generic mainline "defconfig".
# The 000x-*.patch files above (alientek panel driver / CONFIG_DRM_PANEL_
# ALIENTEK_MIPI_LCD) only modify stm32mp257_defconfig, so without this the
# patches have no effect and 48010000.display-controller stays stuck in
# "deferred probe pending" (panel "alientek,mipi-lcd" has no bound driver).
KERNEL_DEFCONFIG = "stm32mp257_defconfig"
SRC_URI:append:atk-stm32mp257d = " ${@oe.utils.conditional('ATK_PCIE_EPF_VGA', '1', 'file://atk-kvm-hid.config', '', d)}"
KERNEL_CONFIG_FRAGMENTS:append:atk-stm32mp257d = " ${@oe.utils.conditional('ATK_PCIE_EPF_VGA', '1', d.getVar('UNPACKDIR') + '/atk-kvm-hid.config', '', d)}"

SRC_URI:append = " ${@oe.utils.conditional('ATK_LEGACY_VGA_ACTIVE', '1', 'file://atk-legacy-ep.patch', '', d)}"

SRC_URI:append = " file://atk-pcie-ep-perst-phy.patch"
SRC_URI:append = " file://atk-pcie-ep-reset-bars.patch"

# Lab only: size the VGA expansion ROM before link training (no ROM data).
ATK_PCIE_ROM_TEST ?= "0"
SRC_URI:append = " ${@'file://atk-pcie-ep-rom-test.patch' if all(d.getVar(k) == '1' for k in ('ATK_PCIE_EP', 'ATK_PCIE_EPF_VGA', 'ATK_PCIE_ROM_TEST')) else ''}"
ATK_PCIE_ROM_RO_OFF ?= "0"
SRC_URI:append = " ${@'file://atk-pcie-ep-rom-ro-off.patch' if all(d.getVar(k) == '1' for k in ('ATK_PCIE_EP', 'ATK_PCIE_EPF_VGA', 'ATK_PCIE_ROM_TEST', 'ATK_PCIE_ROM_RO_OFF')) else ''}"

SRC_URI += " \
    file://${LINUX_VERSION}/${LINUX_VERSION}${LINUX_SUBVERSION}/0001-stm32mp257-custom-changes-panel-es8388-motorcomm-fus.patch \
	file://${LINUX_VERSION}/${LINUX_VERSION}${LINUX_SUBVERSION}/0002-update-stm32mp257_defconfig.patch \
	file://${LINUX_VERSION}/${LINUX_VERSION}${LINUX_SUBVERSION}/0003-1.-update-stm32mp257_develop_defconfig.patch \
	file://${LINUX_VERSION}/${LINUX_VERSION}${LINUX_SUBVERSION}/0004-net-phy-motorcomm-switch-back-to-the-in-tree-driver.patch \
	file://${LINUX_VERSION}/${LINUX_VERSION}${LINUX_SUBVERSION}/0005-usb-typec-tcpm-fusb302-switch-back-to-the-upstream-T.patch \
	file://${LINUX_VERSION}/${LINUX_VERSION}${LINUX_SUBVERSION}/0006-ASoC-es8388-fix-format-mask-headphone-IRQ-and-the-re.patch \
	file://${LINUX_VERSION}/${LINUX_VERSION}${LINUX_SUBVERSION}/0007-drm-panel-alientek-mipi-fix-device-node-leak-and-unk.patch \
	file://${LINUX_VERSION}/${LINUX_VERSION}${LINUX_SUBVERSION}/0008-arm64-defconfig-drop-the-redundant-_bak-copy.patch \
	file://${LINUX_VERSION}/${LINUX_VERSION}${LINUX_SUBVERSION}/0009-net-phy-motorcomm-reapply-YT8531-clock-output-config.patch \
	file://${LINUX_VERSION}/${LINUX_VERSION}${LINUX_SUBVERSION}/0010-spi-sram-cleanup.patch \
	file://${LINUX_VERSION}/${LINUX_VERSION}${LINUX_SUBVERSION}/0011-leds-add-aw2013-qcom-driver.patch \
	file://${LINUX_VERSION}/${LINUX_VERSION}${LINUX_SUBVERSION}/trace-enable.config \
	file://${LINUX_VERSION}/${LINUX_VERSION}${LINUX_SUBVERSION}/mr75203.config \
	file://${LINUX_VERSION}/${LINUX_VERSION}${LINUX_SUBVERSION}/aw2013.config \
    "

# trace-enable.service needs event tracing to provide /sys/kernel/debug/tracing/set_event.
KERNEL_CONFIG_FRAGMENTS:append:atk-stm32mp257d = " \
    ${UNPACKDIR}/${LINUX_VERSION}/${LINUX_VERSION}${LINUX_SUBVERSION}/trace-enable.config \
    ${UNPACKDIR}/${LINUX_VERSION}/${LINUX_VERSION}${LINUX_SUBVERSION}/mr75203.config \
    ${UNPACKDIR}/${LINUX_VERSION}/${LINUX_VERSION}${LINUX_SUBVERSION}/aw2013.config \
    "

# Both drivers must be available before userspace without module packages.
do_compile:prepend:atk-stm32mp257d() {
    for option in CONFIG_I2C_STM32F7 CONFIG_LEDS_AW2013_QCOM; do
        grep -qx "$option=y" ${B}/.config || bbfatal "$option must be built in"
    done
    if grep -q '^CONFIG_LEDS_AW2013=' ${B}/.config; then
        bbfatal "The upstream and ATK AW2013 drivers claim the same device"
    fi
}

# ------------------------------------------------
# Generate Kernel Makefile for usage of EXTERNAL DT with cubemx devicetree
# ------------------------------------------------
autogenerate_makefile_for_external_dt_cubemx() {
    [ "${ENABLE_CUBEMX_DTB}" -ne 1 ] && return
    [ "${CUBEMX_EXTDT_ENABLE_MK}" -ne 1 ] && return

    if [ -e "${STAGING_EXTDT_DIR}/${EXTDT_DIR_LINUX}/Makefile" ]; then
        [ "${CUBEMX_EXTDT_FORCE_MK}" -ne 1 ] && return
    fi

    echo "# SPDX-License-Identifier: GPL-2.0-only" > ${WORKDIR}/Makefile.external_dt
    echo "" >>  ${WORKDIR}/Makefile.external_dt

    dtb=$(echo ${STM32MP_DEVICETREE} | tr ' ' '\n' | uniq | tr '\n' ' ')
    if [ "${ARCH}" = "arm" ]; then
        echo "dtb-\$(TARGET_ARM32) += \\" >> ${WORKDIR}/Makefile.external_dt
        for devicetree in ${dtb}; do
            echo "    ${devicetree}.dtb \\" >> ${WORKDIR}/Makefile.external_dt
        done
        echo "" >> ${WORKDIR}/Makefile.external_dt
    fi
    if [ "${ARCH}" = "arm64" ]; then
        echo "dtb-\$(TARGET_ARM64) += \\" >> ${WORKDIR}/Makefile.external_dt
        for devicetree in ${dtb}; do
            echo "    ${devicetree}.dtb \\" >> ${WORKDIR}/Makefile.external_dt
        done
        echo "" >> ${WORKDIR}/Makefile.external_dt
    fi

    cp -f ${WORKDIR}/Makefile.external_dt ${STAGING_EXTDT_DIR}/${EXTDT_DIR_LINUX}/Makefile

}
python() {
    machine_overrides = d.getVar('MACHINEOVERRIDES').split(':')
    if "stm32mpcommonmx" in machine_overrides:
        d.appendVarFlag('do_configure', 'prefuncs', ' autogenerate_makefile_for_external_dt_cubemx')
}
