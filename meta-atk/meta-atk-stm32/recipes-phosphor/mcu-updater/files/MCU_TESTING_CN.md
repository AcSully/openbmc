# ATK MCU 固件升级测试说明

本文记录 NUCLEO-F411RE MCU 与 ATK OpenBMC 板之间的升级测试，包括 Robot Framework 硬件测试、手动中断测试，以及 bootloader 复位/掉电故障注入测试。

## 1. 测试对象与文件

| 项目 | 当前配置 |
|---|---|
| MCU | STM32F411RE，NUCLEO-F411RE 测试板 |
| BMC | `192.168.156.153` |
| MCU SMP UART | BMC `/dev/ttySTM3`，115200 baud |
| Robot 用例 | `openbmc-test-automation/oem/atk/test_mcu_smp_update.robot` |
| 续传辅助脚本 | `openbmc-test-automation/oem/atk/files/mcu_partial_upload.py` |
| 正常 MCU 应用 | `/tmp/F411_OTA_App.bin`（测试时先复制到 BMC） |
| 回滚测试应用 | `/tmp/F411_OTA_App_USART1_500ms.bin`（测试时先复制到 BMC） |
| MCU 调试串口 | USART2，经 ST-Link Virtual COM，115200 8N1 |

Robot 测试会通过 SSH 在 BMC 上运行 `atk-mcu-update`，并实际写入、复位 MCU。只对专用且可恢复的测试板运行。

## 2. 当前 Robot 用例

Robot 文件目前包含五个用例：

| 用例 | 验证内容 | 通过条件 |
|---|---|---|
| `Upload Trial Boot And Confirm MCU Image` | 上传有效应用、试启动并确认 | updater 返回 0，并报告 `MCU rebooted and confirmed the new image` |
| `Reject Invalid Vector Image Without Activating It` | 将正常镜像首个 4 字节跳过，形成无效初始栈指针 | MCU 返回 MCUmgr 错误，镜像不激活 |
| `Reject Image Larger Than The MCU Application Slot` | 上传 131073 字节镜像；应用槽上限为 131072 字节 | MCU 在激活前返回 MCUmgr 错误 |
| `Resume Interrupted MCU Image Upload` | helper 上传并确认一个 16 字节分块后关闭串口；updater 再从 MCU 返回的偏移续传 | 进度从 `16/` 开始，升级最终确认成功 |
| `Reject Unconfirmed MCU Image And Verify Rollback` | 使用不确认试运行镜像的旧版应用 | updater 报告 `rolled back`，Robot 将预期回滚判为通过 |

无效向量和超限镜像测试只应失败在上传校验阶段，不应进入 `PENDING` 或 `TRIAL`。回滚用例中 updater 返回非零是预期结果；Robot 检查错误中包含 `rolled back`。

## 3. 运行 Robot 测试

在 Linux 测试机进入 `openbmc-test-automation`：

```bash
cd /home/niuke/develop/STM32MP2/openbmc-test-automation
```

先做 dry-run。dry-run 只检查 Robot 文件和关键字，不连接板子：

```bash
python -m robot --dryrun oem/atk/test_mcu_smp_update.robot
```

运行完整五用例套件：

```bash
python -m robot \
  -v OPENBMC_HOST:192.168.156.153 \
  -v OPENBMC_PASSWORD:'<BMC_PASSWORD>' \
  -v MCU_IMAGE_BMC_PATH:/tmp/F411_OTA_App.bin \
  -v MCU_ROLLBACK_TEST_IMAGE_BMC_PATH:/tmp/F411_OTA_App_USART1_500ms.bin \
  -v MCU_UART_DEVICE:/dev/ttySTM3 \
  -o f411-output.xml \
  -l f411-log.html \
  -r f411-report.html \
  oem/atk/test_mcu_smp_update.robot
```

预期结果：`5 tests, 5 passed, 0 failed`。Robot 输出中的测试套件汇总也会显示 `PASS`，因此屏幕上可能看到六行 `PASS`，但实际用例数以末尾汇总为准。

运行单个用例时加 `--test`，例如：

```bash
python -m robot \
  --test "Upload Trial Boot And Confirm MCU Image" \
  -v OPENBMC_HOST:192.168.156.153 \
  -v OPENBMC_PASSWORD:'<BMC_PASSWORD>' \
  -v MCU_IMAGE_BMC_PATH:/tmp/F411_OTA_App.bin \
  -v MCU_UART_DEVICE:/dev/ttySTM3 \
  oem/atk/test_mcu_smp_update.robot
```

不要把真实密码写入测试文档或提交到仓库。

## 4. 手动测试：串口中断与 MCU 复位

以下步骤已在测试板上手动验证。

### 同一 MCU 会话续传

1. 在 BMC 上开始只上传、不激活：

   ```bash
   atk-mcu-update --port /dev/ttySTM3 --baudrate 115200 \
     --chunk-size 16 /tmp/F411_OTA_App.bin
   ```

2. 到约 10%–20% 时按 `Ctrl+C`，不复位 MCU。
3. 用同一命令重试。观察进度从中断偏移附近继续，而不是从头开始。
4. 再运行带 `--activate --activation-timeout 180` 的升级命令，确认镜像。

已记录的一次结果：第一次在约 `3360/27280` 字节中断，重试从 `3376/27280` 继续；随后上传完成并确认。

### 中断后复位 MCU，再重新上传

1. 用同一条 upload-only 命令上传到约 10%–20%，按 `Ctrl+C`。
2. 按 NUCLEO 板上的 MCU Reset。
3. 不重启 BMC，重新执行完整的 `--activate` 升级。

复位会清除 RAM 中的上传会话，因此新进度从镜像开头重新开始。已记录的一次结果：中断于约 `4752/27280` 字节，复位后重试从 `16/27280` 开始，最后确认成功。

## 5. Bootloader 复位与掉电故障注入

以下测试版 bootloader 仅用于测试，不能作为常规固件部署：

| 测试场景 | 测试镜像 | 注入位置 |
|---|---|---|
| `BACKUP_VALID` 写入后复位 | `F411_OTA_Bootloader_ResetAfterBackup.bin` | `BACKUP_VALID` 元数据成功写入后、安装候选镜像前 |
| 部分写入后复位 | `F411_OTA_Bootloader_ResetDuringInstall.bin` | 候选镜像首个 256 字节写入完成后 |
| 部分写入后保持，等待实际断电 | `F411_OTA_Bootloader_PowerCutAfterFirstBlock.bin` | 首个 256 字节写入完成后停机等待 |

三个镜像位于：

```text
STMCU/NUCLEO_F411RE_SMP_OTA/F411_OTA_Bootloader/Debug/
```

### 复位注入测试

用 ST-Link 将相应测试镜像写到 MCU 地址 `0x08000000`，然后运行单个正常升级 Robot 用例。串口应记录测试钩子、重启后的 `BACKUP_VALID` 恢复、重试安装和应用确认。测试结果不能只看 Robot 的 PASS；还要确认对应注入标记确实出现。

### 实际掉电测试

1. 写入 `F411_OTA_Bootloader_PowerCutAfterFirstBlock.bin`。
2. 开始正常升级；调试串口出现以下消息时，bootloader 已停在测试点：

   ```text
   [BOOT] TEST fault injection: waiting for power cut after first application block
   ```

3. 切断 MCU 板的实际供电，确认板上电源指示灯熄灭，等待数秒后恢复供电。仅按 NRST 不算掉电。切断 MCU 电源时还要避免 BMC UART TX 或其他信号线通过 I/O 给 MCU 反向供电。
4. 预期重启后出现 `metadata state=BACKUP_VALID`、`recovering interrupted install from BACKUP_VALID`、`retry install rc=0`，最终应用确认成功。

本轮实际掉电测试的 Robot updater 返回 0，并报告 `MCU rebooted and confirmed the new image`；串口日志只捕获到掉电停点，未捕获恢复后的 bootloader 细节。因此端到端升级恢复已验证，但恢复分支的串口轨迹未留档。

这些受控测试验证的是 Flash 擦写操作之间的持久状态恢复；它们不模拟 Flash 单次擦除或编程脉冲内部掉电。

### 测试后恢复普通 bootloader

测试结束后必须用普通版覆盖测试版：

```text
STMCU/NUCLEO_F411RE_SMP_OTA/F411_OTA_Bootloader/Debug/F411_OTA_Bootloader.bin
```

写入地址为 `0x08000000`。bootloader 当前约 18 KB，手动选择扇区时只擦写 Sector 0 和 Sector 1；不要全片擦除，也不要擦除应用、OTA 元数据、staging 或 backup 区域。普通版不定义故障注入宏。恢复后已通过一次正常升级用例，串口未出现测试钩子。

所有这些 bootloader 文件均写入 MCU，不需要复制到 BMC。MCU 应用 `.bin` 才由 BMC 的 `atk-mcu-update` 上传。

## 6. 已完成验证与未覆盖项

截至 2026-12-09，已完成：

- 五个 Robot HIL 用例连续运行：`5 tests, 5 passed, 0 failed`。
- 中断续传、MCU 复位后重新上传、回滚后再次升级的手动验证。
- `BACKUP_VALID` 写入后复位，以及候选应用首个 256 字节写入后复位的故障注入恢复测试。
- 首个 256 字节写入后切断 MCU 供电的端到端升级测试；updater 最终确认新镜像。
- 测试完成后恢复普通 bootloader，并再次通过正常升级用例。

尚未覆盖：Flash 单次擦除/编程操作中途断电、供电电压缓慢跌落、元数据扇区本身损坏等故障注入。这些测试需要更精确的电源/复位控制夹具。
