# ATK BMC ↔ MCU 固件升级协议

本文定义 BMC 与 MCU 之间的完整升级控制面和数据面。协议采用 MCUmgr SMP Group 0（OS）和 Group 1（Image Management）的命令语义及 Zephyr SMP UART console 帧格式；MCU 不必运行 Zephyr 或 MCUboot。MCU 端负责实现兼容的 SMP 服务，并把命令映射到现有厂商 bootloader 和 Flash 布局。

## 1. 协议范围与目标

升级必须支持：读取当前镜像状态、向 staging 上传镜像、请求安装、重启、试运行确认，以及未确认时由 bootloader 回滚。BMC 在收到“已确认且正在运行”的状态前不得报告升级成功。

标准命令语义与传输封装应保持兼容。厂商 bootloader 的私有细节（分区地址、备份、安装、看门狗和回滚）只在 MCU 内部处理，不扩展成 BMC 私有线协议。

> 兼容性提示：这是本项目选定的 SMP 子集/配置文件。SMP 命令是否真正可用取决于 MCU 服务端实现；不能仅因 MCU 使用 Zephyr 或复用 Zephyr transport 就认为升级生命周期已具备。

## 2. 命令配置文件

SMP 头部中的 Group ID、Command ID 和 operation 使用下表。多字节头字段均为大端序。

| Group | Command | Operation | 用途 |
|---:|---:|---|---|
| 0 OS | 0 Echo | Read (`0`) | 可用于链路探测，实现为可选 |
| 0 OS | 5 Reset | Write (`2`) | 完成 pending 标记后请求 MCU 重启 |
| 1 Image Management | 0 State | Read (`0`) | 查询运行、候选、pending、confirmed 状态 |
| 1 Image Management | 0 State | Write (`2`) | `confirm:false` 将指定候选标记为试运行；`confirm:true` 确认当前试运行镜像 |
| 1 Image Management | 1 Upload | Write (`2`) | 上传镜像到 staging |
| 1 Image Management | 5 Erase | Write (`2`) | 可选的 staging/候选清理；实现应谨慎限制目标 |
| 1 Image Management | 6 Slot Info | Read (`0`) | 可选，报告镜像槽容量和版本信息 |

Group 1 Command 0 的字段遵循 MCUmgr Image Management 的状态读写语义：Read 响应返回 `images` 数组；Write 使用 `hash` 和 `confirm` 控制镜像试运行/确认。`confirm:false` 表示将指定镜像标记为 test/pending；`confirm:true` 表示确认当前运行镜像。Command 1 Upload 中可选的 `upgrade` 字段只表示拒绝非升级版本，不代表激活或 pending 请求。具体 CBOR 键和响应应与所采用 Zephyr 版本的 Image Management 规范一致。

本项目 MCU 的 bootloader 自行实现 pending、试运行、确认和回滚，不依赖 MCUboot。不要把“上传完成”误当作“已激活”。

## 3. 完整升级时序

```mermaid
sequenceDiagram
    autonumber
    participant B as BMC updater
    participant T as SMP transport
    participant S as MCU SMP 服务
    participant F as staging Flash
    participant L as 厂商 bootloader
    participant A as 新应用

    B->>T: Group 1 Cmd 0 Read：查询状态
    T->>S: 完整 SMP 请求
    S-->>B: 当前版本、活动镜像和状态
    loop 分块上传
        B->>T: Group 1 Cmd 1 Write：off、data
        Note over B,T: 首块包含 len、sha
        T->>S: SMP 请求
        S->>F: 校验偏移/容量并写 staging
        S-->>B: Write Response：下一个 off
    end
    S->>S: 校验完整长度、hash、向量表及策略
    B->>T: Group 1 Cmd 0 Write：hash + confirm=false
    T->>S: 请求将候选标记为试运行
    S->>L: 持久化 PENDING 状态
    S-->>B: State Write 成功
    B->>T: Group 0 Cmd 5 Write：请求重启
    T->>L: 接受重启请求
    L->>L: 备份旧应用，安装候选并标记 TRIAL
    L->>A: 启动新应用
    A->>A: 执行启动自检
    alt 自检通过
        A->>L: Group 1 Cmd 0 Write：hash + confirm=true
        L->>L: 持久化 CONFIRMED，清理备份
    else 超时、看门狗复位或启动失败
        L->>L: 下次启动恢复备份并记录 ROLLED_BACK
    end
    B->>T: Group 1 Cmd 0 Read：复查状态
    T-->>B: CONFIRMED 或 ROLLED_BACK/错误
```

### BMC 客户端行为

1. 升级前读取状态并保存目标 MCU 身份、活动镜像 hash/版本。
2. 只接受预期格式、大小和兼容目标的固件文件；上传期间按 MCU 返回的 `off` 继续。
3. 上传成功后发送 Group 1 State Write，带候选 `hash` 和 `confirm:false` 请求试运行。只有服务端确认 pending 已持久化后才发送 Reset。
4. 等待 MCU 重启，然后轮询 Group 1 State；通信暂时不可用属于重启窗口，不可直接判成功或失败。
5. 仅当候选 hash 对应的镜像正在运行且已确认时报告成功。报告回滚状态、超时或无法确认时必须失败并保留诊断信息。

## 4. SMP 报文格式

SMP 头部为 8 字节：

| 偏移 | 字段 | 长度 | 说明 |
|---:|---|---:|---|
| 0 | Operation | 1 | Read `0`、Read Response `1`、Write `2`、Write Response `3`、错误响应使用 SMP 定义值 |
| 1 | Flags | 1 | 当前为 `0` |
| 2 | Payload length | 2 | 后续 CBOR payload 的字节数 |
| 4 | Group ID | 2 | 例如 Image Management 为 `1` |
| 6 | Sequence | 1 | 请求序号；响应回显 |
| 7 | Command ID | 1 | 具体命令编号 |

头部之后是 CBOR map。CBOR 字符串使用 UTF-8；`sha`、`hash` 和 `data` 是 byte string，不是十六进制文本。

### Image Upload 请求

首块示意：

```text
{
  "off": 0,
  "len": <完整固件字节数>,
  "sha": <完整固件 SHA-256 的 32 字节>,
  "data": <本块固件原始字节>
}
```

中间及末块至少包含 `off` 和 `data`。可选 `upgrade: true` 仅要求服务端拒绝版本不高于当前版本的候选，不能用来激活镜像或设置 pending。服务端成功响应至少带 `off`，其值为可靠写入后的下一个期望偏移。当前默认块大小为 96 字节，但服务端必须依据收到的 `data` 长度处理，不能把 96 作为协议常量。

服务端必须检查连续偏移、总长度、容量、重复/乱序块和 Flash 写入结果。只有整个镜像长度和 SHA-256 均通过后才可响应最终上传成功。上传成功本身不等于 pending；BMC 必须再发送 Image State Write (`confirm:false`) 明确请求试运行。

### Image State

Read 响应应遵循 Image Management 的 `images` 数组语义，至少能让 BMC 区分：当前运行镜像、候选镜像、是否 pending、是否 confirmed，以及镜像 hash 和版本。采用厂商 bootloader 时，标准字段映射到其持久化状态。若标准结构无法表达 `TRIAL` 或 `ROLLED_BACK`，用运行镜像 hash、pending/confirmed 字段和升级请求前保存的候选 hash 判定，并可增加不冲突的厂商扩展字段供诊断。

试运行请求的核心字段：

```text
{"hash": <候选镜像 SHA-256>, "confirm": false}
```

服务端仅对已完整上传并通过策略校验的镜像接受此请求，并在返回成功前持久化 PENDING。该镜像将在下次复位时被 bootloader 试运行。

确认请求的核心字段：

```text
{"hash": <正在试运行镜像的 SHA-256>, "confirm": true}
```

服务端只允许当前试运行镜像确认。hash 必须匹配，确认状态须可靠持久化后才返回成功。重放旧 hash、确认非活动镜像或无试运行镜像时应返回错误。

### OS Reset

使用 Group 0 Command 5 Write 请求重启。MCU 应先完成 SMP 响应发送，再执行重启。升级期间只有在持久化的候选状态为 PENDING 时，bootloader 才执行候选安装；普通重启不得将尚未请求升级的 staging 内容当作候选。

## 5. SMP UART console 绑定

SMP/CBOR payload 与物理接口无关。UART 是当前 NUCLEO-F411RE 示例的默认承载：115200、8 data bits、无校验、1 stop bit。UART 必须专用于 SMP，不得混入 shell、启动信息或调试日志。

Zephyr SMP console 帧：帧体 Base64 编码；首帧标记 `06 09`，后续帧标记 `04 14`，末尾为换行 `0x0A`。首帧解码数据以 2 字节大端长度开头，长度计 SMP 报文加 2 字节 CRC，不计长度字段。CRC 为 CRC16-CCITT（poly `0x1021`，初值 `0`），大端序。UART 最大帧长按 Zephyr 默认 127 字节（含标记和换行）处理。

若改用 SPI、I²C 或其他链路，替换 transport/framing 层，SMP 头、CBOR 命令及升级状态语义保持不变。不可未经规范约定把 UART Base64 和 CRC 外层用于其他总线。

## 6. MCU 安全和可靠性要求

- 上传只写 staging，不能覆盖正在运行的应用。
- 完整校验至少包含长度、SHA-256、芯片/板型兼容性和有效向量表；量产还应做数字签名验证和版本/防降级策略。SHA-256 本身不证明固件来源可信。
- 对 flash 元数据使用掉电安全的双副本或追加记录、序号和校验，确保每个升级状态在断电后可恢复。
- 在安装候选前备份旧应用；先验证备份，再擦除/写入活动应用。任一阶段复位后必须按持久状态安全继续或回滚。
- 新应用只能在必要外设初始化和自检通过后确认。确认前使用独立看门狗限制试运行时间；未确认复位必须回滚。
- 确认成功后才清理旧镜像备份。回滚完成后上报可诊断状态，不得把失败升级误报成功。
- UART/SPI/I²C 的收发错误、非法 CBOR、越界长度、错误 hash、无效签名及 flash 错误都必须返回错误，且不能使 MCU 跳转到未验证镜像。

## 7. 当前硬件配置与命令

STM32F411RE 示例当前 Flash 布局见 [`MCU_UPDATE_DESIGN_CN.md`](MCU_UPDATE_DESIGN_CN.md)。该文档中的 Sector 7 用作旧应用备份是待实现设计；实现前必须核实链接地址、擦写边界和 bootloader 是否覆盖该区。

BMC 当前命令支持上传模式和显式完整升级模式。仅上传：

```sh
atk-mcu-update --port /dev/ttySTM3 --baudrate 115200 firmware.bin
```

完整升级需使用 `--activate`：

```sh
atk-mcu-update --port /dev/ttySTM3 --baudrate 115200 \
  --activate --activation-timeout 90 firmware.bin
```

此选项依次查询状态、上传、发送试运行请求、重启并等待 MCU 报告确认。当前代码尚未在 STM32CubeIDE 完整链接或实体板上验证；首次部署前必须通过 SWD 烧录匹配的新 bootloader 和应用。

## 8. 参考资料

- Zephyr 4.5.0 MCUmgr SMP Protocol Specification：`doc/services/device_mgmt`。
- Zephyr SMP UART transport：`doc/services/device_mgmt/smp_transport.rst`。
- Zephyr Image Management Group 1：`doc/services/device_mgmt/smp_groups/smp_group_1.rst`。
- Zephyr OS Management Group 0：`doc/services/device_mgmt/smp_groups/smp_group_0.rst`。
- Zephyr SMP server 示例：`samples/subsys/mgmt/mcumgr/smp_svr`。

本协议限定了项目需要的能力。Zephyr 默认镜像管理后端常与 MCUboot 的镜像槽机制关联；采用其他 bootloader 时，需要实现兼容 SMP handler 并验证状态映射，不能假设 Zephyr 默认 server 可直接替代厂商 bootloader。
