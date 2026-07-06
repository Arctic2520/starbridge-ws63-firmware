# WS63 主控端

## 模块定位

主控端运行于 HiSilicon WS63 平台，通过 UART 与 SS928 通信，并以星闪 SLE Server 角色管理被控节点，实现灯光时序下发、节点状态汇总和传感器数据采集。

## 核心能力

- UART JSON Line 指令解析。
- `sequence_start`、`sequence_stop` 和状态查询。
- 星闪 SLE 广播、连接、服务和通知。
- 被控节点注册、在线状态和 ACK 管理。
- 红外灯周期任务协调。
- INA3221、SHT40、BMI270 数据采集。
- SoftAP 与本地状态页面。
- CRC16 数据完整性校验。

## 核心目录

| 路径 | 功能 |
|---|---|
| `app_main.c` | 系统入口和模块初始化 |
| `uart` | SS928 串口通信 |
| `protocol` | JSON 指令和状态协议 |
| `sle` | 星闪 Server、短帧与节点管理 |
| `measure` | 测量与灯光时序 |
| `drivers` | 电源、温湿度和姿态传感器 |
| `wifi` | SoftAP 与本地 HTTP 服务 |

## 数据链路

```text
SS928
→ UART sequence_start
→ 主控端解析任务参数
→ 星闪 LED_SEQ_START
→ 被控端执行灯光
→ 星闪 ACK/STATUS
→ 主控端汇总状态
→ UART 上报 SS928
```

## 硬件接口

- UART2：连接 SS928，115200 8N1。
- UART0：开发调试。
- 星闪 SLE：主控端 Server。
- I2C：INA3221、SHT40、BMI270。
- GPIO：触发与板级控制。

## 构建与烧录

使用 HiSpark Studio 对应 WS63 SDK 工程配置进行编译，并通过开发板烧录接口下载固件。

