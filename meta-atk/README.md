# meta-atk

Aggregate layer for ATK board support. The functional machine and recipe layer is
`meta-atk-stm32/`.

The default machine template loads this aggregate layer, the ATK board layer, and
the required OpenBMC and ST layers. Use:

```sh
. ./setup atk-stm32
```
