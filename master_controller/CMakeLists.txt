#===============================================================================
# @brief cmake file for total_control main controller
# Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
#===============================================================================

set(SOURCES "${SOURCES}"
    "${CMAKE_CURRENT_SOURCE_DIR}/app_main.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/board_bmh63_pins.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/drivers/ina3221.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/drivers/sht40.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/drivers/bmi270_port.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/drivers/soft_i2c.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/drivers/trigger_output.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/drivers/sensor_manager.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/drivers/board_self_test.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sle/sle_main_controller.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sle/sle_packet.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sle/sle_remote_cmd.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/control/control_command.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/control/remote_light_control.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/wifi/wifi_main_controller.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/wifi/wifi_data_server.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/wifi/wifi_command_server.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/wifi/wifi_http_server.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/debug/web_debug.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/drivers/bmi270_bosch/bmi2.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/drivers/bmi270_bosch/bmi270.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/drivers/bmi270_bosch/bmi270_ws63_port.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/uart/ss928_uart.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/protocol/ss928_protocol.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/control/measure_sequence.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sle/node_registry.c"
    PARENT_SCOPE)
