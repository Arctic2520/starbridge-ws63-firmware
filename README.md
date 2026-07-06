# StarBridge WS63 Firmware

StarBridge WS63 Firmware contains the embedded source code for the master controller and remote light node used by the StarBridge intelligent monitoring system.

## Architecture

```text
SS928 Edge Computer
        │ UART JSON Line
        ▼
WS63 Master Controller
        │ SparkLink Low Energy (SLE)
        ▼
WS63 Remote Node
        │ GPIO / I2C
        ▼
Infrared LED and Sensors
```

## Repository Structure

| Directory | Role |
|---|---|
| `master_controller/` | UART command handling, SLE server, node registry, light-sequence coordination and sensor aggregation |
| `remote_node/` | SLE client, infrared LED control, command acknowledgement and sensor reporting |
| `docs/` | Wiring, protocol and GitHub publication guides |

## Hardware Platform

- HiSilicon WS63 / BM-H63
- LiteOS
- SparkLink Low Energy
- INA3221 power monitor
- SHT40 temperature and humidity sensor
- BMI270 inertial sensor
- BQ24650 charging-status interface
- Infrared LED driver controlled by GPIO12

## Main Features

- JSON Line communication between SS928 and the master controller.
- Low-latency SLE communication between two WS63 devices.
- Configurable infrared LED period, on-time, duration and start delay.
- Command sequence number, task hash, CRC16 and acknowledgement tracking.
- Power, temperature, humidity and motion sensing.
- Automatic SLE discovery and reconnection.
- Local SoftAP status interface.
- Safe stop handling for the complete light sequence.

## Communication Flow

```text
sequence_start
→ UART parser
→ measurement sequence
→ SLE LED_SEQ_START
→ remote LED execution
→ SLE ACK / STATUS
→ UART event / status report

sequence_stop
→ UART parser
→ SLE LED_SEQ_STOP
→ remote LED off
→ stop acknowledgement
```

## Serial Interface

| Item | Value |
|---|---|
| Baud rate | 115200 |
| Data format | 8N1 |
| Frame format | UTF-8 JSON followed by `\n` |
| Master UART2 TX | GPIO8 |
| Master UART2 RX | GPIO7 |

## Build

1. Install the WS63 SDK and HiSpark Studio toolchain.
2. Place `master_controller` and `remote_node` in the SDK application samples directory.
3. Select the corresponding application in the HiSpark project configuration.
4. Build the master-controller firmware.
5. Build the remote-node firmware.
6. Flash each image to its corresponding WS63 board.

See [Wiring and Flashing](docs/wiring-and-flashing.md) for hardware details.

## Documentation

- [Wiring and Flashing](docs/wiring-and-flashing.md)
- [Communication Protocol](docs/protocol.md)
- [GitHub Publication Guide](docs/github-publication-guide.md)
- [Third-Party Notices](THIRD_PARTY_NOTICES.md)

## Source Licensing

Project-authored portions are available under the MIT license. Individual source files retain their original copyright and license notices. The Bosch BMI270 driver is distributed under BSD-3-Clause. HiSilicon platform-derived files are excluded from the root MIT grant and remain subject to the applicable WS63 SDK terms. See [License Scope](LICENSE_SCOPE.md).
