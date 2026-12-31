#===============================================================================
# @brief CMake file for StarBridge WS63 master_controller (total_control)
#===============================================================================

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../common")
    set(STARBRIDGE_COMMON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../common")
    set(STARBRIDGE_THIRD_PARTY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../third_party")
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../starbridge_common")
    set(STARBRIDGE_COMMON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../starbridge_common")
    set(STARBRIDGE_THIRD_PARTY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../starbridge_third_party")
else()
    message(FATAL_ERROR "StarBridge common/ directory not found next to master_controller")
endif()

set(MASTER_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/app_main.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/board_bmh63_pins.c"
    "${STARBRIDGE_COMMON_DIR}/json/json_lite.c"
    "${STARBRIDGE_COMMON_DIR}/protocol/sle_packet.c"
    "${STARBRIDGE_COMMON_DIR}/drivers/ina3221.c"
    "${STARBRIDGE_COMMON_DIR}/drivers/sht40.c"
    "${STARBRIDGE_COMMON_DIR}/drivers/soft_i2c.c"
    "${STARBRIDGE_COMMON_DIR}/drivers/bmi270_port.c"
    "${STARBRIDGE_COMMON_DIR}/drivers/sensor_manager.c"
    "${STARBRIDGE_THIRD_PARTY_DIR}/bmi270_bosch/bmi2.c"
    "${STARBRIDGE_THIRD_PARTY_DIR}/bmi270_bosch/bmi270.c"
    "${STARBRIDGE_THIRD_PARTY_DIR}/bmi270_bosch/bmi270_ws63_port.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/drivers/trigger_output.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/drivers/board_self_test.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sle/sle_main_controller.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sle/sle_remote_cmd.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/sle/node_registry.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/control/control_command.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/control/remote_light_control.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/control/measure_sequence.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/wifi/wifi_main_controller.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/wifi/wifi_data_server.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/wifi/wifi_command_server.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/wifi/wifi_http_server.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/debug/web_debug.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/uart/ss928_uart.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/protocol/ss928_protocol.c"
)

set(SOURCES "${SOURCES}" ${MASTER_SOURCES} PARENT_SCOPE)

set(PUBLIC_HEADER
    "${PUBLIC_HEADER}"
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/drivers"
    "${CMAKE_CURRENT_SOURCE_DIR}/sle"
    "${STARBRIDGE_COMMON_DIR}"
    "${STARBRIDGE_COMMON_DIR}/drivers"
    "${STARBRIDGE_COMMON_DIR}/protocol"
    "${STARBRIDGE_COMMON_DIR}/json"
    "${STARBRIDGE_THIRD_PARTY_DIR}/bmi270_bosch"
    PARENT_SCOPE
)
