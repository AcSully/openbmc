# meta-atk-stm32

Functional OpenEmbedded/OpenBMC board layer for the ATK STM32MP257DAK3. It owns
the machine configuration, CubeMX project, BSP overrides, network recipe,
OpenBMC packagegroup, and LED configuration. The generic STM32MP BSP comes from
`meta-st`.

Machine: `atk-stm32mp257d`

The default template is used by:

```sh
. ./setup atk-stm32
```
