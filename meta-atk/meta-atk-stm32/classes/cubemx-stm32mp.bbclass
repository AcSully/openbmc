# Board DT paths; staging is provided by external-dt-stm32mp2-develop.
inherit external-dt
ENABLE_CUBEMX_DTB = "1"
CUBEMX_EXTDT_ENABLE_MK = "0"
CUBEMX_EXTDT_FORCE_MK = "0"
EXTDT_DIR_TF_A = "CA35/DeviceTree/${CUBEMX_PROJECT_NAME}/tf-a"
EXTDT_DIR_TF_A_SERIAL = "${EXTDT_DIR_TF_A}"
EXTDT_DIR_UBOOT = "CA35/DeviceTree/${CUBEMX_PROJECT_NAME}/u-boot"
EXTDT_DIR_UBOOT_SERIAL = "${EXTDT_DIR_UBOOT}"
EXTDT_DIR_OPTEE = "CA35/DeviceTree/${CUBEMX_PROJECT_NAME}/optee-os"
EXTDT_DIR_OPTEE_SERIAL = "${EXTDT_DIR_OPTEE}"
EXTDT_DIR_LINUX = "CA35/DeviceTree/${CUBEMX_PROJECT_NAME}/kernel"
do_configure[depends] += "${EXTDT_SRC_PROVIDER}:do_configure"
