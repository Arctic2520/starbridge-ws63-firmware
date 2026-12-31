# StarBridge WS63 Firmware（星桥哨兵星闪固件）

[![Firmware CI](https://github.com/Arctic2520/starbridge-ws63-firmware/actions/workflows/ci.yml/badge.svg)](https://github.com/Arctic2520/starbridge-ws63-firmware/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

[简体中文](README.md) | [English](README_en.md)

**StarBridge WS63 Firmware** 是星桥哨兵（StarBridge）智能光学监测系统的嵌入式星闪固件仓库，运行于 **海思 HiSilicon WS63（BM-H63）+ LiteOS** 平台，包含 **主控端（`master_controller`）** 与 **远端红外补光节点（`remote_node`）** 两套完整固件，以及双端共享的协议与传感器驱动层。

---

## 系统架构

```text
SS928 边缘计算网关
        │  UART2 JSON Line (115200 8N1, GPIO8 TX / GPIO7 RX)
        ▼
WS63 主控端 (master_controller / SLE Server)
  ├─ 板载 I2C1: INA3221 电源监控 + 内部 SHT40 + BMI270 IMU
  ├─ 软件 I2C : 外部 SHT40 环境探头 (GPIO10 SCL / GPIO12 SDA)
  └─ Wi-Fi SoftAP 本地诊断面板 (/ & /debug)
        │
        │  星闪低功耗 SparkLink Low Energy (SLE, CRC16-CCITT 二进制帧)
        ▼
WS63 被控端 (remote_node / SLE Client)
  ├─ GPIO12 -> TPS92512 PDIM 恒流红外 LED 零累积漂移脉冲控制
  ├─ 板载 I2C1: INA3221 (太阳能/电池/3V3) + SHT40 + BMI270
  ├─ BQ24650 太阳能充电状态采集与控制 (STAT1/STAT2/CHG_DIS)
  └─ SLE 断链自动关灯保护 (Fail-Safe) + SoftAP 本地调试面板
```

---

## 仓库目录结构

| 目录 / 文件 | 说明 |
|---|---|
| `master_controller/` | WS63 主控端业务源码（UART2 网关通信、测量序列状态机、SLE Server、节点注册表、Web 诊断） |
| `remote_node/` | WS63 远端节点源码（SLE Client、零漂移红外 LED 控制器、BQ24650 状态监测、本地 Web 调试） |
| `common/` | 双端共享代码：SLE 二进制帧协议与 CRC16（`protocol/`）、统一传感器驱动（`drivers/`）、轻量安全 JSON 库（`json/`） |
| `third_party/bmi270_bosch/` | 单份 Bosch Sensortec 官方 BMI270 驱动库及 WS63 I2C 移植层（BSD-3-Clause） |
| `scripts/` | `install_to_ws63_sdk.py`（一键接入 WS63 SDK）与 `verify_repo.py`（CMake/头文件/工程规范静态校验） |
| `tools/` | `ss928_simulator.py`（PC 端串口模拟器，无需 SS928 主板即可联调双端 WS63） |
| `tests/` | 不依赖私有 SDK 的主机端 C11 单元测试套件（协议封包、CRC、JSON 防注入、传感器寄存器换算） |
| `docs/` | [硬件接线与烧录指南](docs/wiring-and-flashing.md)、[UART & SLE 通信协议规范](docs/protocol.md) |

---

## 核心特性

- **UART JSON Line 边缘控制协议**：与 SS928 通过单行 UTF-8 JSON 交互，支持 `sequence_start`、`sequence_stop`、`get_status`、`emergency_off` 及异步事件上报。
- **星闪 SLE 低时延可靠短帧**：紧凑 `packed` 二进制协议帧（Magic `0x53475359`），内置命令序号、任务 Hash 关联与 **CRC16-CCITT** 完整性校验，编译期 `_Static_assert` 锁定帧长。
- **零累积漂移红外脉冲控制**：被控端基于硬件 TCXO 时钟绝对相位取模控制 `GPIO12`（TPS92512），消除 RTOS 调度抖动跨周期累积，且在星闪断连时自动安全关灯。
- **多维环境与电源遥测**：统一封装 INA3221 三通道电压/电流（主控 DC/UPS/3V3、被控太阳能 `100 mΩ`/电池 `20 mΩ`/3V3 `50 mΩ`）、内外双路 SHT40 温湿度与露点凝露评估、BMI270 六轴姿态及 BQ24650 充电状态。
- **开箱即用工程化保障**：提供一键接入 WS63 SDK 脚本、PC 串口模拟器以及 GitHub Actions CI（GCC ASan/UBSan 单元测试 + `cppcheck` 静态分析）。

---

## 快速开始

### 1. 一键接入海思 WS63 SDK 并编译

安装海思 WS63 SDK（`fbb_ws63`）与 HiSpark Studio 后，在仓库根目录运行：

```bash
python scripts/install_to_ws63_sdk.py --sdk-src D:/path/to/fbb_ws63/src
```

脚本会自动将 `master_controller`（映射为 `total_control`）、`remote_node`（映射为 `peripheral_LED`）、`common` 与 `third_party` 同步至 SDK 的 `application/samples/`，并自动注册 `CMakeLists.txt` 与 `Kconfig` 条目：

1. 在 HiSpark Studio 中打开 `fbb_ws63/src`，目标选择 `ws63-liteos-app`。
2. **编译主控端**：在 Menuconfig `Sample → Enable the Sample of total_control` 勾选启用，编译并烧录至主控板。
3. **编译被控端**：切换勾选 `Enable the Sample of peripheral_LED`，编译并烧录至被控板。

详细引脚分配与接线请参见 **[硬件接线与烧录指南](docs/wiring-and-flashing.md)**。

### 2. 使用 PC 串口模拟器快速联调（无需 SS928）

使用 USB-TTL（CH340，3.3V）连接主控板 `GPIO8 (TX)` / `GPIO7 (RX)` / `GND` 后：

```bash
pip install pyserial
# 查询主控及已连接星闪远端节点的完整遥测状态
python tools/ss928_simulator.py --port COM5 --cmd status

# 启动 20 秒红外脉冲序列（周期 2000ms，亮灯 300ms）
python tools/ss928_simulator.py --port COM5 --cmd start --seconds 2 --duration 20 --on-ms 300

# 手动停止序列
python tools/ss928_simulator.py --port COM5 --cmd stop --task-id sim_task_001
```

### 3. 本地运行主机端单元测试与静态检查

无需安装 WS63 交叉编译链，使用任意标准 C11 编译器（GCC / Clang）即可验证核心逻辑：

```bash
python scripts/verify_repo.py

gcc -std=c11 -O2 -Wall -Wextra -Werror -DSTARBRIDGE_HOST_TEST \
  -Icommon -Icommon/json -Icommon/protocol -Icommon/drivers -Imaster_controller \
  tests/test_host_suite.c common/json/json_lite.c common/protocol/sle_packet.c \
  common/drivers/ina3221.c common/drivers/sht40.c \
  master_controller/protocol/ss928_protocol.c master_controller/control/control_command.c \
  -lm -o build_host_tests && ./build_host_tests
```

---

## 文档索引

- [硬件接线与烧录指南 (Wiring & Flashing)](docs/wiring-and-flashing.md)
- [通信协议规范 (UART JSON Line & SLE Binary Frames)](docs/protocol.md)
- [主控端模块说明](master_controller/README.md) | [被控端模块说明](remote_node/README.md)
- [贡献指南](CONTRIBUTING.md) | [更新日志](CHANGELOG.md) | [安全策略](SECURITY.md)
- [许可证适用范围](LICENSE_SCOPE.md) | [第三方开源声明](THIRD_PARTY_NOTICES.md)

## 开源许可

- 本项目原创业务代码、协议实现、传感器驱动、测试与文档采用 **[MIT License](LICENSE)** 授权。
- `third_party/bmi270_bosch/` 下的 Bosch Sensortec 官方驱动遵循 **[BSD-3-Clause](LICENSES/BSD-3-Clause-Bosch.txt)** 许可。
- 基于海思 WS63 SDK Sample 改造的平台初始化文件保留其原始版权声明，详见 [LICENSE_SCOPE.md](LICENSE_SCOPE.md) 与 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
