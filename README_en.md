# StarBridge WS63 Firmware

[![Firmware CI](https://github.com/Arctic2520/starbridge-ws63-firmware/actions/workflows/ci.yml/badge.svg)](https://github.com/Arctic2520/starbridge-ws63-firmware/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

[简体中文](README.md) | [English](README_en.md)

**StarBridge WS63 Firmware** provides the embedded C source code for the **Master Controller** and **Remote Infrared Light Node** in the StarBridge intelligent optical monitoring system, built on **HiSilicon WS63 (BM-H63) + LiteOS + NearLink / SparkLink Low Energy (SLE)**.

---

## System Architecture

```text
SS928 Edge Computer
        │  UART2 JSON Line (115200 8N1, GPIO8 TX / GPIO7 RX)
        ▼
WS63 Master Controller (master_controller / SLE Server)
  ├─ HW I2C1 : INA3221 power monitor + internal SHT40 + BMI270 IMU
  ├─ SW I2C  : External SHT40 probe (GPIO10 SCL / GPIO12 SDA)
  └─ SoftAP  : Local HTTP console & hardware diagnostics (/ & /debug)
        │
        │  SparkLink Low Energy (SLE, CRC16-CCITT packed binary frames)
        ▼
WS63 Remote Node (remote_node / SLE Client)
  ├─ GPIO12  : Zero-drift phase-locked IR LED pulse control (TPS92512 PDIM)
  ├─ HW I2C1 : INA3221 (Solar/Battery/3V3) + SHT40 + BMI270 IMU
  ├─ BQ24650 : Solar charger status & control (STAT1/STAT2/CHG_DIS)
  └─ Safety  : Automatic LED shutoff on SLE link loss + local SoftAP UI
```

---

## Repository Layout

| Path | Role |
|---|---|
| `master_controller/` | UART2 JSON command handling, SLE server, node registry, measurement sequence coordinator, and Web debug server |
| `remote_node/` | SLE client, phase-locked IR LED controller, command ACK, BQ24650 charger monitoring, and telemetry reporting |
| `common/` | Shared SLE binary frame builders/validators (`protocol/`), unified sensor drivers (`drivers/`), and safe `json_lite` helpers (`json/`) |
| `third_party/bmi270_bosch/` | Single shared copy of the official Bosch Sensortec BMI270 driver and WS63 I2C port (`BSD-3-Clause`) |
| `scripts/` | `install_to_ws63_sdk.py` (one-command WS63 SDK installer) and `verify_repo.py` (CMake/include/hygiene verifier) |
| `tools/` | `ss928_simulator.py` (PC USB-UART CLI simulator for testing without an SS928 edge computer) |
| `tests/` | Host-side C11 unit test suite for wire protocol, CRC16/CRC8, JSON parsing, and register math |
| `docs/` | [Wiring and Flashing](docs/wiring-and-flashing.md) and [Communication Protocol](docs/protocol.md) |

---

## Quick Start

### 1. Integrate into HiSilicon WS63 SDK

Install the WS63 SDK (`fbb_ws63`) and HiSpark Studio, then run:

```bash
python scripts/install_to_ws63_sdk.py --sdk-src D:/path/to/fbb_ws63/src
```

Open `fbb_ws63/src` in HiSpark Studio (`ws63-liteos-app` target), enable either `total_control` (master) or `peripheral_LED` (remote node) under **Sample Configuration**, build, and flash each board. See [Wiring and Flashing](docs/wiring-and-flashing.md) for full pinouts.

### 2. Benchtop Testing Without SS928

Connect a 3.3V USB-to-UART adapter to the master board's `GPIO8 (TX)` / `GPIO7 (RX)` / `GND`:

```bash
pip install pyserial
python tools/ss928_simulator.py --port COM5 --cmd status
python tools/ss928_simulator.py --port COM5 --cmd start --seconds 2 --duration 20 --on-ms 300
python tools/ss928_simulator.py --port COM5 --cmd stop --task-id sim_task_001
```

### 3. Host Unit Tests & Static Verification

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

## Licensing

Project-authored firmware modules, protocol definitions, sensor drivers, tooling, and documentation are licensed under the **[MIT License](LICENSE)**. The Bosch BMI270 driver in `third_party/bmi270_bosch/` is distributed under **[BSD-3-Clause](LICENSES/BSD-3-Clause-Bosch.txt)**. HiSilicon SDK sample-derived platform files retain their original notices; see [LICENSE_SCOPE.md](LICENSE_SCOPE.md) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
