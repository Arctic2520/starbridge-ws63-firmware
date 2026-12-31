# License Scope

## MIT-Licensed Material

The root [MIT License](LICENSE) applies to all project-authored firmware modules, protocol definitions, sensor drivers, host tests, integration scripts, and documentation bearing the notice `Copyright (c) 2026 Arctic2520` / `SPDX-License-Identifier: MIT`.

## Bosch Sensortec BMI270 Driver

Files inside `third_party/bmi270_bosch/` (`bmi2.c`, `bmi2.h`, `bmi270.c`, `bmi270.h`, `bmi2_defs.h`) are official Bosch Sensortec material distributed under the **BSD-3-Clause** license. Their original file headers are authoritative, and a reference copy is provided at [LICENSES/BSD-3-Clause-Bosch.txt](LICENSES/BSD-3-Clause-Bosch.txt). The WS63 I2C port adapter `bmi270_ws63_port.c/.h` is project-authored under MIT.

## HiSilicon Platform Sample-Derived Material

Platform adaptation files derived from WS63 SDK samples (such as `sle_main_controller.c/.h`, `sle_peripheral_client.c/.h`, `wifi_main_controller.c/.h`, `wifi_http_server.c/.h`) retain their original `Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd.` notices. Those HiSilicon-originated portions are not relicensed by the root MIT grant and remain governed by the applicable WS63 SDK distribution terms.

## Contributions

Contributors license their project-authored contributions under the root MIT license unless a file explicitly states another license.
