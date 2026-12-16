# ATK MCU updater

This directory is the source of truth for the MCU update protocol and its BMC-side client. It contains the protocol contract, BMC package notes, and MCU implementation guidance. Keep MCU-side design and test documentation here so the BMC and MCU implementations use one specification.

## Documents

- [`MCU_PROTOCOL_CN.md`](MCU_PROTOCOL_CN.md): wire protocol, supported SMP commands, and UART framing.
- [`MCU_UPDATE_DESIGN_CN.md`](MCU_UPDATE_DESIGN_CN.md): end-to-end staged update, trial boot, confirmation, and rollback behavior for the current STM32F411 layout.
- [`MCU_TESTING_CN.md`](MCU_TESTING_CN.md): Robot Framework HIL cases, manual interruption checks, bootloader fault injection, power-cut procedure, and verified results.

## Update flow

The intended complete flow is:

1. BMC reads MCU image state and records the currently running image.
2. BMC uploads the candidate through SMP Image Upload to staging flash.
3. MCU validates image size, vector table, hash, compatibility, and (when provisioned) signature. After successful upload, BMC sends Image State Write with the candidate hash and `confirm: false` to request a test boot.
4. BMC requests the standard SMP OS reset. The vendor bootloader backs up the current application, installs the candidate, and starts it as a trial image.
5. The candidate confirms itself after application-level startup checks. If it resets or fails to confirm, the bootloader restores the backup on the next boot.
6. BMC reads state again and reports success only when the new image is confirmed and running.

MCUboot is not required. The MCU implements the SMP commands and maps their semantics to its existing vendor bootloader and flash layout. The BMC client must not claim success based only on a successful upload response.

## Transport

UART is the default transport adapter. The UART must be dedicated to SMP and must not concurrently carry a shell or logs:

```sh
atk-mcu-update --port /dev/ttySTM3 firmware.bin
```

An alternative transport can be supplied as a Python adapter implementing `atk_mcu_updater.transport.SmpTransport` and selected with `--transport module:Class`. Adapter constructor settings are passed as a JSON object with `--transport-options`. The SMP payload and command semantics remain transport-independent; only framing and exchange change.

## Current implementation status

The source implements `--activate`, SMP Image State read/write, SMP OS Reset, trial confirmation, and bootloader rollback for the F411 example. The default command remains upload-only. The MCU application and bootloader build with STM32CubeIDE 2.2.0 Debug. Hardware validation on 2026-12-09 passed five Robot Framework HIL cases, plus manual upload-resume, reset-recovery, and test-only bootloader fault-injection checks; see [`MCU_TESTING_CN.md`](MCU_TESTING_CN.md) for commands and limits. The test-only bootloader images are not production images; restore the ordinary bootloader after fault-injection tests. The SMP updater updates the application image and does not update the bootloader. This package does not register a Redfish target or claim the standard OpenBMC Software Manager D-Bus interfaces; those integrations are separate work.
