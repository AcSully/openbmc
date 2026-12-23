IMAGE_INSTALL:append:atk-stm32mp257d = " stm32mp257dak3-network u-boot-fw-config-stm32mp resize-helper atk-mcu-updater"
IMAGE_INSTALL:append:atk-stm32mp257d = " atk-host-led atk-fault-led"
IMAGE_INSTALL:append:atk-stm32mp257d = " atk-inventory-id"

IMAGE_INSTALL:append:atk-stm32mp257d = " ${@oe.utils.conditional('ATK_PCIE_EP', '1', 'atk-pcie-ep', '', d)}"
