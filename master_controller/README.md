# WS63 主控端 (`master_controller`)

## 模块定位

主控端运行于 HiSilicon WS63（BM-H63）平台，通过 `UART2`（`GPIO8 TX / GPIO7 RX`）与 SS928 边缘计算网关通信，并以星闪 SLE Server 角色管理远端补光节点，负责灯光脉冲序列下发、远端节点状态注册汇总、板载多传感器采集与本地 Web 在线硬件诊断。

## 目录结构

| 路径 | 功能 |
|---|---|
| `app_main.c` | 系统启动序列、外设初始化与 LiteOS 多任务创建 |
| `board_bmh63_pins.c/.h` | 主控板级引脚复用、外部 SHT40 软件 I2C（`GPIO10/GPIO12`）与安全电平初始化 |
| `uart/` | SS928 `UART2` 批量读取、互斥定点格式化上报与异步事件队列 |
| `protocol/` | SS928 JSON Line 指令解析（基于 `common/json/json_lite`） |
| `control/` | 测量序列生命周期管理（`measure_sequence`）与手动灯光触发校验 |
| `sle/` | 星闪 SLE Server、指令重发封装与线程安全远端节点注册表（`node_registry`） |
| `drivers/` | 板级开机自检（`board_self_test`）与本地调试脉冲输出（`trigger_output`） |
| `wifi/` & `debug/` | 本地 SoftAP HTTP 控制台（`/`）与 I2C/寄存器级在线诊断面板（`/debug`） |
| `../common/` | 双端共享的 `sle_packet`、INA3221（`20/20/50 mΩ`）、内外双路 SHT40、BMI270 驱动 |

## 构建方式

通过根目录 `python scripts/install_to_ws63_sdk.py --sdk-src <WS63_SDK_SRC>` 接入 SDK 后，在 HiSpark Studio 的 Menuconfig 中启用 `ENABLE_TOTAL_CONTROL` 编译烧录。
