#===============================================================================
# @brief cmake file for peripheral_LED receiver node
# Copyright (c) HiSilicon (Shanghai) Technologies Co., Ltd. 2024. All rights reserved.
#===============================================================================

set(SOURCES "${SOURCES}"
    "${CMAKE_CURRENT_SOURCE_DIR}/app_main.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/board_bmh63_pins.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/drivers/ina3221.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/drivers/sht40.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/drivers/bmi270_port.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/drivers/sensor_manager.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/led/led_controller.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sle/sle_peripheral_client.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sle/sle_packet.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/wifi/peripheral_wifi.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/wifi/peripheral_http_server.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/drivers/bmi270_bosch/bmi2.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/drivers/bmi270_bosch/bmi270.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/drivers/bmi270_bosch/bmi270_ws63_port.c"
    PARENT_SCOPE)
