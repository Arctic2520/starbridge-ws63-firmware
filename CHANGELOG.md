# Changelog

All notable changes to **StarBridge WS63 Firmware** are documented in this file.

## [0.2.0] - 2026-12-31

### Added
- Extracted unified `common/` modules (`json_lite`, `sle_packet`, `sensor_types`, `ina3221`, `sht40`, `soft_i2c`, `bmi270_port`, `sensor_manager`) and deduplicated `third_party/bmi270_bosch/` (~23,000 duplicate lines removed).
- Restored `master_controller/debug/web_debug.c` and `web_debug.h` with `CONFIG_WEB_DEBUG_ENABLE` Kconfig toggle.
- Added host-side C11 unit test suite (`tests/test_host_suite.c`), static repository verifier (`scripts/verify_repo.py`), one-command WS63 SDK installer (`scripts/install_to_ws63_sdk.py`), and PC UART simulator (`tools/ss928_simulator.py`).
- Added GitHub Actions CI workflow (`.github/workflows/ci.yml`), Issue/PR templates, `SECURITY.md`, and bilingual Chinese/English documentation.
- Added compile-time `_Static_assert` wire size checks on all 5 SLE packed frame structures and CRC16 validation on legacy `REMOTE_CMD` packets.
- Added fail-safe automatic IR LED shutoff on SLE link disconnect (`CONFIG_LED_SAFE_OFF_ON_SLE_DISCONNECT`).

### Fixed
- **INA3221 current scaling on Master Controller**: Ported the 13-bit signed shunt register `/ 8` bit-alignment fix and `uV / mOhm = mA` debug conversion (previously 8× high on telemetry current and 125× low on raw debug mA).
- **INA3221 solar shunt default on Remote Node**: Corrected CH1 shunt resistor default from `20 mOhm` to `100 mOhm` per receiver schematic `SCH_接收端_2026-06-25.pdf` (`R1 = 100 mΩ`).
- **Master Controller INA3221 alert pin mapping & external SHT40 GPIO**: Aligned `PIN_INA_CRIT = GPIO13` / `PIN_INA_WARN = GPIO14` and external SHT40 SW-I2C `SCL = GPIO10` / `SDA = GPIO12` with master schematic `SCH_发射端+主控端_2026-06-25.pdf`.
- **LiteOS stack overflow hazard in `ss928_uart_send_status_report()`**: Moved the 4 KB JSON buffer and node snapshot buffer off the 8 KB task stack under `g_uart_tx_mutex`, replaced `snprintf("%f")` calls with fixed-point formatters, and added a non-blocking ring queue for SLE callback events.
- **Cumulative LED blink frequency drift on Remote Node**: Replaced relative per-edge delay timing with TCXO phase-locked modular timing `(now - blink_epoch_ms) % period_ms`.
- **RTOS multi-task thread safety**: Added `osal_mutex` protection to `sensor_manager`, `measure_sequence`, `node_registry`, and `led_controller`.
- **HTTP `/api/sequence/stop` empty `task_id` response**: Preserved active `task_id` copy prior to clearing sequence state.
- **SHT40 condensation evaluation**: Guarded condensation calculation on `internal_valid` and incorporated external ambient temperature differential against internal dew point.
- **SPDX & license header scope**: Replaced copied template headers on project-authored files with `SPDX-License-Identifier: MIT` so `LICENSE_SCOPE.md` accurately covers project-authored code.

## [0.1.0] - 2026-07-06

### Added
- Initial public source release of `master_controller` and `remote_node` firmware for HiSilicon WS63.
