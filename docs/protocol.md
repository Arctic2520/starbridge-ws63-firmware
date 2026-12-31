# Communication Protocol Specification

StarBridge WS63 Firmware implements a two-tier communication architecture:
1. **SS928 ↔ WS63 Master Controller**: UTF-8 **JSON Line** (`115200 8N1`, newline `\n` delimited) over `UART2` (`GPIO8` TX / `GPIO7` RX).
2. **WS63 Master ↔ WS63 Remote Node**: Compact **packed Little-Endian binary frames** protected by **CRC16-CCITT** over **SparkLink Low Energy (SLE)** SSAP Notify / Write.

---

## 1. UART2 JSON Line Protocol (SS928 ↔ Master)

- **Physical layer**: `115200` baud, `8` data bits, no parity, `1` stop bit (`8N1`), max line length `1024` bytes.
- **Framing**: One compact UTF-8 JSON object per line, terminated by `\n` (`\r\n` is tolerated on RX).

### 1.1 Downlink Commands (SS928 → Master)

#### `sequence_start` — Start timed IR LED pulsing
```json
{
  "type": "sequence_start",
  "seq": 1,
  "task_id": "task_001",
  "src": "ss928",
  "dst": "ws63_master",
  "timestamp": 1782360000100,
  "data": {
    "target_nodes": ["node_001"],
    "mode": 1,
    "seconds": 2,
    "duration": 20,
    "extraction_mode": 1,
    "led_period_ms": 2000,
    "led_on_ms": 300,
    "led_start_delay_ms": 0
  }
}
```
- `target_nodes`: Array of `"node_001"`..`"node_008"`, numeric node IDs, or `"broadcast"` (`0xFFFF`). Defaults to `[1]` if omitted.
- `led_period_ms`: Blink cycle period in ms (defaults to `seconds * 1000` if `0`).
- `led_on_ms`: High-time per cycle in ms (must satisfy `10 <= led_on_ms < led_period_ms`; defaults to `min(300, led_period_ms / 3)` if `0`).
- `duration`: Total sequence duration in seconds (`0` = run until `sequence_stop`, otherwise auto-stops on both Remote and Master).

#### `sequence_stop` — Stop active sequence
```json
{"type":"sequence_stop","seq":2,"task_id":"task_001","src":"ss928","dst":"ws63_master","data":{"reason":"manual_stop"}}
```

#### `get_status` — Immediate status snapshot query
```json
{"type":"get_status","seq":3}
```

#### `emergency_off` — Broadcast immediate LED shutoff
```json
{"type":"emergency_off","seq":4}
```

### 1.2 Uplink Messages (Master → SS928)

| `type` | Trigger | Purpose |
|---|---|---|
| `uart_boot` | Master boot | Announces UART2 readiness and baudrate |
| `ack` | Command received | Immediate UART receipt acknowledgement (`ack_for`, `ack_for_seq`, `status`) |
| `sequence_event` | SLE send / remote ACK / timeout | Asynchronous lifecycle events (`led_seq_start_sent`, `remote_led_ack`, `led_seq_stop_sent`, `duration_timeout`) |
| `status_report` | Periodic (`5s`) / `get_status` / stop | Full telemetry of Master (INA3221 DC/UPS/3V3, internal/external SHT40, BMI270, fault flags) and all `remote_nodes` |
| `error` | Parse / validation / link failure | Structured error code (`json_parse_failed`, `param_invalid`, `REMOTE_NODE_OFFLINE`, `uart_line_overflow`) |

Example `status_report`:
```json
{
  "type": "status_report",
  "seq": 20,
  "task_id": "task_001",
  "src": "ws63_master",
  "dst": "ss928",
  "timestamp": 0,
  "data": {
    "master": {
      "device_id": "ws63_master001",
      "sle_state": "connected",
      "wifi_debug": "ap_active",
      "fault_flags": 0,
      "power": {"dc_voltage_v": 12.1, "dc_current_a": 0.18, "ups_voltage_v": 12.0, "ups_current_a": 0.00, "v3v3_voltage_v": 3.31, "v3v3_current_a": 0.12},
      "environment": {"internal_temp_c": 27.4, "internal_humidity_rh": 52.1, "external_temp_c": 24.8, "external_humidity_rh": 60.3},
      "imu": {"acc_x_mg": 4, "acc_y_mg": -8, "acc_z_mg": 1002, "gyro_x_mdps": 0, "gyro_y_mdps": 120, "gyro_z_mdps": -60, "valid": true}
    },
    "remote_nodes": [
      {
        "node_id": "node_001",
        "online": true,
        "last_ack_seq": 1001,
        "led_state": "blinking",
        "rssi": -54,
        "fault_flags": 0,
        "power": {"solar_bus_v": 16.4, "solar_current_ma": 185, "battery_bus_v": 12.3, "system_current_ma": 420, "v3v3_bus_v": 3.30, "v3v3_current_ma": 85},
        "environment": {"board_temperature_c": 28.9, "board_humidity_rh": 58.2},
        "imu": {"acc_x_mg": 2, "acc_y_mg": 5, "acc_z_mg": 997, "gyro_x_mdps": 0, "gyro_y_mdps": 0, "gyro_z_mdps": 0, "valid": true},
        "charger": {"chg_stat1_level": 0, "chg_stat2_level": 1, "charger_state": "charging", "charger_disable_cmd": 0}
      }
    ]
  }
}
```

---

## 2. SparkLink Low Energy (SLE) Binary Frame Protocol

Defined in [`common/protocol/sle_packet.h`](../common/protocol/sle_packet.h).

### 2.1 Common Header & Integrity

- **Byte order**: Little-Endian
- **Common 8-byte header**:
  - `uint32_t magic` = `0x53475359` (`"SGSY"`)
  - `uint8_t version` = `1`
  - `uint8_t packet_type`
  - `uint16_t length` = total packet size minus 8-byte header
- **CRC16-CCITT**: Polynomial `0x1021`, initial value `0xFFFF`, no reflection, no final XOR (standard CRC-16/CCITT-FALSE; `"123456789"` → `0x29B1`), computed over all bytes preceding the trailing `uint16_t crc16`.

### 2.2 SLE Packet Catalog

| Type ID | Struct Name | Wire Size | Direction | Transport | Purpose |
|---:|---|---:|---|---|---|
| `0x01` | `main_status_packet_t` | `68 B` | Master → Remote | SSAP Notify | Periodic master telemetry (`1s`) |
| `0x02` | `main_status_packet_t` | `68 B` | Master → Remote | SSAP Notify | Immediate fault alert |
| `0x03` | `remote_light_cmd_packet_t` | `31 B` | Master → Remote | SSAP Notify | Manual Web debug light trigger |
| `0x04` | `remote_light_ack_packet_t` | `22 B` | Remote → Master | SSAP Write | Command execution ACK + LED state |
| `0x06` | `led_sequence_cmd_packet_t` | `37 B` | Master → Remote | SSAP Notify | Formal `LED_SEQ_START` / `STOP` / `OFF` |
| `0x07` | `remote_node_status_packet_t` | `64 B` | Remote → Master | SSAP Write | Periodic remote sensor + charger telemetry (`5s`) |

### 2.3 `led_sequence_cmd_packet_t` (`0x06`, 37 Bytes) Layout

| Offset | Type | Field | Description |
|---:|---|---|---|
| `0` | `uint32_t` | `magic` | `0x53475359` |
| `4` | `uint8_t` | `version` | `1` |
| `5` | `uint8_t` | `packet_type` | `0x06` (`SLE_PACKET_TYPE_LED_SEQ_CMD`) |
| `6` | `uint16_t` | `length` | `29` |
| `8` | `uint32_t` | `cmd_seq` | Monotonic command sequence number |
| `12` | `uint32_t` | `task_hash` | DJB2 hash of `task_id` |
| `16` | `uint16_t` | `target_node_id` | `1..N` or `0xFFFF` (broadcast) |
| `18` | `uint8_t` | `cmd` | `0=STOP`, `1=START`, `2=OFF` |
| `19` | `uint32_t` | `period_ms` | Blink period in ms |
| `23` | `uint16_t` | `on_time_ms` | High pulse width per cycle in ms |
| `25` | `uint32_t` | `duration_ms` | Total run duration in ms (`0` = until `STOP`) |
| `29` | `uint16_t` | `start_delay_ms` | Initial delay before first pulse in ms |
| `31` | `uint8_t` | `extraction_mode` | `0=corner`, `1=spot` |
| `32` | `uint8_t[3]` | `reserved` | Zero-padded |
| `35` | `uint16_t` | `crc16` | CRC16-CCITT over bytes `[0..34]` |
