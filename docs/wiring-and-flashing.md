# Wiring and Flashing Guide

## 1. Master Controller Pinout (`BM-H63 / WS63`)

Verified against schematic `SCH_发射端+主控端_2026-06-25.pdf`:

| Peripheral / Link | WS63 GPIO | Direction / Bus | Details |
|---|---|---|---|
| SS928 Edge UART2 TX | `GPIO8` (`Pin19`) | `UART2_TXD` | Connect to SS928 CH340 `RX` (`115200 8N1`) |
| SS928 Edge UART2 RX | `GPIO7` (`Pin20`) | `UART2_RXD` | Connect to SS928 CH340 `TX` (`115200 8N1`) |
| Onboard Debug/Flash | `GPIO17` / `GPIO18` | `UART0` | Onboard CH340N USB Type-C (`115200 8N1`) |
| Internal I2C1 Bus | `GPIO15` (SDA) / `GPIO16` (SCL) | `I2C1` (`400 kHz`) | INA3221 (`0x40`), Internal SHT40 (`0x44`), BMI270 (`0x68` / `0x69`) |
| External SHT40 Probe | `GPIO10` (SCL) / `GPIO12` (SDA) | Software I2C (Open-Drain) | Connector `CN1` (`0x44`, avoids internal SHT40 address collision) |
| INA3221 Alerts | `GPIO13` (`CRIT`) / `GPIO14` (`WARN`) | GPIO Input (Pull-up) | Active-low falling-edge interrupts |
| BMI270 Interrupt | `GPIO00` (`Pin2`) | GPIO Input | `BMI270_INT1` |

**Master INA3221 Shunt Resistors**:
- `CH1` (DC Main Input): `20 mΩ`
- `CH2` (UPS Input): `20 mΩ`
- `CH3` (3.3V System): `50 mΩ`

---

## 2. Remote Light Node Pinout (`BM-H63 / WS63`)

Verified against schematic `SCH_接收端_2026-06-25.pdf`:

| Peripheral / Link | WS63 GPIO | Direction / Bus | Details |
|---|---|---|---|
| Infrared LED Driver | `GPIO12` (`Pin24`) | GPIO Output | Drives `TPS92512 PDIM` (`HIGH` = LED ON, `LOW` = LED OFF, ~1A constant current) |
| Internal I2C1 Bus | `GPIO15` (SDA) / `GPIO16` (SCL) | `I2C1` (`400 kHz`) | INA3221 (`0x40`), Board SHT40 (`0x44`), BMI270 (`0x69` primary, `0x68` fallback) |
| BQ24650 Charger Status | `GPIO10` (`STAT1`) / `GPIO02` (`STAT2`) | GPIO Input | Active-low open-drain: `0/1`=charging, `1/0`=full, `1/1`=standby, `0/0`=fault |
| BQ24650 Charge Disable | `GPIO05` (`Pin7`) | GPIO Output | `LOW` = allow solar charging (default), `HIGH` = disable charging |
| INA3221 Alerts | `GPIO13` (`WARN`) / `GPIO14` (`CRIT`) | GPIO Input (Pull-up) | Active-low falling-edge interrupts |
| Onboard Debug/Flash | `GPIO17` / `GPIO18` | `UART0` | Onboard CH340N USB Type-C (`115200 8N1`) |

**Remote Node INA3221 Shunt Resistors**:
- `CH1` (Solar Input `SOLAR_FUSED` → `SOLAR_PROT`): **`100 mΩ`**
- `CH2` (Battery / System `VSYS_12V`): `20 mΩ`
- `CH3` (3.3V System): `50 mΩ`

---

## 3. SLE Wireless Identity

| Device | Default SLE MAC | SSAP Role | Service UUID |
|---|---|---|---|
| Master Controller | `11:22:33:44:55:67` | Server (`TOTAL_CTRL`) | `0x060B` |
| Remote Light Node (`node_001`) | `11:22:33:44:55:68` | Client | `0x060B` |

---

## 4. SDK Integration & Flashing Procedure

1. Run the installer script to link/copy this repository into your WS63 SDK tree:
   ```bash
   python scripts/install_to_ws63_sdk.py --sdk-src D:/path/to/fbb_ws63/src
   ```
2. Open `fbb_ws63/src` in **HiSpark Studio** and select target `ws63-liteos-app`.
3. **Master Controller**:
   - In Menuconfig, enable `Sample → Enable StarBridge total_control (WS63 Master Controller)` (ensure `peripheral_LED` is disabled).
   - Build and flash onto the Master WS63 board via onboard `UART0` Type-C.
4. **Remote Light Node**:
   - In Menuconfig, disable `total_control` and enable `Sample → Enable StarBridge peripheral_LED (WS63 Remote Light Node)`.
   - Build and flash onto the Remote WS63 board.
5. Power both boards and monitor `UART0` (`115200 8N1`) or run:
   ```bash
   python tools/ss928_simulator.py --port COM5 --cmd status
   ```
   Confirm `"sle_state": "connected"` and `"node_001"` appears under `"remote_nodes"` with `"online": true`.
