# WS63 被控端 (`remote_node`)

## 模块定位

被控端运行于 HiSilicon WS63（BM-H63）平台，以星闪 SLE Client 角色自动扫描并连接主控端，接收红外补光序列命令，通过 `GPIO12` 控制 `TPS92512` 恒流驱动器输出零累积漂移脉冲，并周期上报电源、环境、姿态与太阳能充电状态。

## 目录结构

| 路径 | 功能 |
|---|---|
| `app_main.c` | 系统启动序列、安全引脚状态初始化与 LiteOS 任务调度 |
| `board_bmh63_pins.c/.h` | 被控板级引脚定义（`GPIO12` LED、BQ24650 状态引脚、太阳能 `100 mΩ` 分流默认参数） |
| `led/` | 基于 TCXO 相位锁定的零累积漂移非阻塞红外 LED 状态机（含互斥锁保护） |
| `sle/` | 星闪 SLE Client 自动扫描/配对/重连、CRC16 校验、断链自动关灯保护与遥测上报 |
| `wifi/` | 本地 SoftAP（`PeripheralLED`）与 Web 红外灯调试页面 |
| `../common/` | 双端共享的 `sle_packet`、INA3221（`100/20/50 mΩ`）、SHT40、BMI270（`0x69` 优先）驱动 |

## 构建方式

通过根目录 `python scripts/install_to_ws63_sdk.py --sdk-src <WS63_SDK_SRC>` 接入 SDK 后，在 HiSpark Studio 的 Menuconfig 中启用 `ENABLE_PERIPHERAL_LED` 编译烧录。
