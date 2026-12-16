# STM32F411RE MCU 固件升级设计

本文把 [MCU_PROTOCOL_CN.md](MCU_PROTOCOL_CN.md) 映射到 `STMCU/NUCLEO_F411RE_SMP_OTA` 中的 NUCLEO-F411RE 示例，并记录完整升级实现及其验证状态。

## 1. 当前硬件和 Flash 布局

目标 MCU：STM32F411RE，512 KiB Flash。当前工程 README 描述的分区如下：

| 区域 | 地址 | 大小 | 用途 |
|---|---:|---:|---|
| Sector 0–3 | `0x08000000` | 64 KiB | 厂商 bootloader |
| Sector 4 | `0x08010000` | 64 KiB | OTA 元数据追加日志 |
| Sector 5 | `0x08020000` | 128 KiB | 当前/试运行应用 |
| Sector 6 | `0x08040000` | 128 KiB | 上传 staging |
| Sector 7 | `0x08060000` | 128 KiB | 旧应用回滚备份 |

应用链接基址为 `0x08020000`，上传文件是 raw `.bin`，最大长度受应用分区大小限制。Sector 7 现由 bootloader 用作完整的应用区备份。

## 2. 当前实现与目标设计

### 当前源码实现状态

- MCU SMP 服务端实现 Image State Read/Write、Image Upload 和 OS Reset。
- READY 镜像必须收到 `confirm:false` 才转为 PENDING；普通复位不会安装未请求升级的镜像。
- bootloader 将 Sector 5 备份到 Sector 7，校验后安装候选并标记 TRIAL。
- bootloader 启动候选前启动 IWDG；应用初始化后确认自身并在主循环喂狗。未到达健康主循环或未确认而复位会回滚。
- BMC updater 增加 `--activate`，完成状态读取、上传、试运行请求、复位和确认轮询；默认仍是仅上传。
- 代码已通过本机 C 语法检查和 6 个 BMC Python 单元测试；STM32CubeIDE Debug 构建通过，尚未在实体板验证。

STM32CubeIDE 2.2.0 Debug 构建已完成，0 错误、0 警告。生成文件为：

- `STMCU/NUCLEO_F411RE_SMP_OTA/F411_OTA_Bootloader/Debug/F411_OTA_Bootloader.bin`，写入地址 `0x08000000`。
- `STMCU/NUCLEO_F411RE_SMP_OTA/F411_OTA_App/Debug/F411_OTA_App.bin`，写入地址 `0x08020000`；它也是后续交给 BMC `atk-mcu-update --activate` 的镜像。

首次部署必须用 SWD 烧录新 bootloader 和应用。当前 SMP updater 不负责更新 bootloader。`prebuilt/` 中原有的旧应用测试镜像未包含本次新增的 state、确认和 watchdog 逻辑，不能用于验证完整更新流程。固件尚未在实体板验证。

## 3. 持久状态机

元数据至少要能表达以下状态。字段可扩展现有 append-only 记录，但需要版本化记录格式和 CRC；不要依靠 RAM 标志跨重启。

| 状态 | 含义 | 下次 bootloader 行为 |
|---|---|---|
| EMPTY / APPLIED | 没有待处理升级，当前应用正常 | 启动当前应用 |
| RECEIVING | staging 正在接收 | 保留当前应用；不安装候选 |
| READY | staging 完整且验证通过，但未请求安装 | 保留当前应用；等待 Image State Write 的 test 请求 |
| PENDING | BMC 请求升级已持久化 | 开始备份旧应用和候选安装 |
| BACKUP_VALID | 旧应用备份完成且校验通过 | 可安全继续安装候选 |
| TRIAL | 候选已安装并开始试运行，尚未确认 | 若再次启动仍未确认，则回滚 |
| CONFIRMED | 新应用已确认 | 保留新应用，之后清理备份/staging |
| ROLLED_BACK | 候选失败，旧应用已恢复 | 启动旧应用并向 BMC 报告失败 |
| INVALID | 元数据/镜像损坏或升级操作失败 | 不启动无效镜像；回到已验证备份或进入恢复模式 |

记录应包含单调递增序号、状态、候选 hash/长度、旧应用 hash/长度、记录 CRC 和格式版本。掉电写入新记录时，必须能选择最后一条完整有效记录。记录擦除/回收要保留至少一条有效状态。

源码使用 OTA2 magic 标识扩展后的记录布局。开始新上传前预留足够状态记录；只有 APPLIED、CONFIRMED、ROLLED_BACK、INVALID 等稳定状态允许整理元数据扇区。关键升级状态空间不足时拒绝设置 pending，不能隐式擦除 PENDING/TRIAL 记录。

## 4. 安装和回滚算法

1. **上传**：SMP Upload 写 Sector 6。验证总长、SHA-256、向量表及目标型号/版本策略。完成后记录 READY。
2. **明确请求升级**：BMC 发送 Group 1 State Write，携带候选 `hash` 和 `confirm: false`。服务端只有在 READY 后持久化 PENDING 并回成功。仅有 READY 不触发自动安装。Upload 的可选 `upgrade: true` 只用于拒绝非递增版本，不设置 pending。
3. **请求复位**：BMC 发送 SMP OS Reset。复位前服务端保证 PENDING 已落盘，并先发送完 SMP 响应。
4. **备份旧应用**：bootloader 将整个应用有效范围从 Sector 5 复制到 Sector 7，逐字节回读并校验旧应用 hash。成功后记录 BACKUP_VALID。失败时不得擦除 Sector 5。
5. **安装候选**：擦除 Sector 5，复制 Sector 6 到 Sector 5，校验长度、hash 和向量表。任何写入/验证失败都从 Sector 7 恢复旧应用；确认恢复有效后记录 ROLLED_BACK。
6. **启动试运行**：记录 TRIAL 后跳转新应用。试运行期间不能将旧应用备份作为普通数据覆盖。
7. **确认**：新应用完成必要初始化和自检后，向本地 SMP 服务提交 Group 1 State Write（候选 hash、`confirm: true`）。服务端确认 hash 正是当前 TRIAL 镜像，持久化 CONFIRMED 后才回复成功。
8. **清理**：bootloader 确认 CONFIRMED 持久化后，才允许回收 Sector 7 和 staging。清理操作可延后；不能先擦除备份再落盘 CONFIRMED。
9. **回滚**：若 TRIAL 状态下再次进入 bootloader（看门狗、掉电、应用主动复位等），恢复 Sector 7 到 Sector 5、校验并记录 ROLLED_BACK，然后启动旧应用。回滚状态需保留到 BMC 读到，避免立即清除诊断信息。

## 5. 上电掉电恢复矩阵

| 断电/复位时刻 | 重启后的处理 |
|---|---|
| 上传期间 | 保留当前应用；丢弃或续传未完成 staging，不安装 |
| READY 后、PENDING 前 | 保留当前应用；等待显式升级请求 |
| PENDING 后、备份前 | 重新从当前应用开始备份 |
| 备份过程中 | 当前应用尚未擦除；重做完整备份并校验 |
| BACKUP_VALID 后、写候选过程中 | 依据持久状态重试候选安装；失败则使用已验证备份恢复 |
| TRIAL 后、确认前 | 将视为候选未通过，回滚旧应用 |
| CONFIRMED 后、清理前 | 启动已确认的新应用；可安全重试清理 |
| 回滚写入过程中 | 备份保留；重做恢复，完成校验后才启动旧应用 |

写 Sector 5 期间断电后不得直接跳转到该分区。bootloader 只可启动已校验通过的活动镜像，或进入可恢复状态。

## 6. MCU 端模块边界

建议保持以下边界，先让每层可单独验证：

- **SMP transport**：UART console 分帧/Base64/CRC；未来 SPI/I²C 以独立 transport 替换。
- **SMP command handler**：解析 Group 0 Reset、Group 1 State/Upload；验证 operation、CBOR 类型、请求长度和序号。
- **image staging**：偏移管理、Flash 擦写、容量边界和上传 SHA。
- **image metadata**：掉电安全记录、状态迁移和活动/候选 hash 查询。
- **vendor bootloader adapter**：备份、安装、向量检查、试运行、确认查询和回滚。它不应要求 BMC 知道厂商 Flash 命令。
- **application confirmation**：只在板级自检通过后确认，例如时钟、关键外设、配置读取和主循环健康检查。

## 7. BMC 端完整升级行为

BMC updater 应实现以下步骤并返回阶段性信息：

```text
读取状态 -> 上传镜像 -> 收到校验成功 -> State Write(confirm=false)
-> 请求 Reset
-> 等待 MCU 返回 -> 轮询镜像状态 -> confirmed 则成功，否则失败/回滚
```

当前命令提供 `--activate`；不带该选项时只上传，避免传输调试时意外复位 MCU。完整升级模式在 reset 后轮询状态，并使用有界超时；失败时报告通信错误或回滚状态。

此阶段通过 SMP 串口与 MCU 通信，不等同于 Redfish/Software Manager 固件更新集成。BMC Redfish 任务及 D-Bus 软件对象需要后续独立接入。

## 8. 自动化测试计划

当前硬件测试结果和可重复运行步骤见 [`MCU_TESTING_CN.md`](MCU_TESTING_CN.md)：截至 2026-12-09，五个 Robot Framework HIL 用例通过；另完成了上传续传、MCU 复位恢复和 bootloader 故障注入测试。尚未覆盖的故障场景也列在该文档中。

### 主机侧协议单元测试

使用 fake transport 验证 CBOR 字段、命令头、请求顺序、offset 推进、响应 hash 匹配、超时和错误码。无需 MCU 板即可运行。

### MCU 固件测试

- staging 正常上传、分块边界、空文件、最大镜像、乱序/重复偏移、超容量、坏 SHA、坏向量表。
- 状态读写权限、错误 hash 确认、非 TRIAL 确认、非法 CBOR、未知命令。
- 对 Flash/metadata 进行故障注入，在每个状态迁移和擦写点模拟掉电，再检查能恢复到旧应用或完成升级。
- 确认成功后重启应继续运行新版本；TRIAL 未确认复位必须恢复旧版本。

### 硬件在环测试

仓库中的 Robot Framework 用例位于 `openbmc-test-automation/oem/atk/test_mcu_smp_update.robot`。它要求镜像已放到 BMC 文件系统，且会真正重写并重启 MCU。运行前先 dry-run：

```sh
cd openbmc-test-automation
python -m robot --dryrun oem/atk/test_mcu_smp_update.robot
python -m robot -i MCU_Hardware_Update \
  -v OPENBMC_HOST:192.168.156.153 \
  -v OPENBMC_PASSWORD:'<BMC密码>' \
  -v MCU_IMAGE_BMC_PATH:/tmp/F411_OTA_App.bin \
  -v MCU_ROLLBACK_TEST_IMAGE_BMC_PATH:/tmp/F411_OTA_App_USART1_500ms.bin \
  oem/atk/test_mcu_smp_update.robot
```

先成功安装新应用，再用 `prebuilt/F411_OTA_App_USART1_500ms.bin` 做回滚测试。该旧应用没有试运行确认或 IWDG 喂狗代码，预期 bootloader 超时回滚，Robot 用例检查 updater 返回失败并报告 `rolled back`。

1. 记录初始状态和固件 hash。
2. 上传已知镜像 A，检查 staging/pending 状态。
3. 执行完整升级到镜像 B，检查 MCU 重启后 B 的版本/hash 和 confirmed 状态。
4. 再上传故意不确认的测试镜像，触发试运行复位，确认 MCU 回滚至 B。
5. 负向测试错误 hash、断开 UART、无效固件、超时；确认 updater 不报告成功。
6. 需要在 Robot Framework 用例中标明硬件需求和破坏性操作；仅运行指定 MCU suite，不将 MCU 操作混入默认整仓测试。

硬件测试必须使用专用测试板及可恢复固件。回滚测试会主动重启/改写 MCU，不应在未知生产设备上执行。

## 9. 安全边界

当前示例的 SHA-256 只能发现传输或存储损坏，攻击者仍可构造自己的镜像和对应 SHA。量产前应加入签名验证，公钥放在受保护的 bootloader/只读配置区域，并制定密钥轮换、版本兼容和防降级策略。还应考虑 UART 物理访问控制和更新授权。安全验证必须在写入活动应用之前完成。
