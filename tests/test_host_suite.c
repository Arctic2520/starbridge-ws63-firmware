/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: Host-side unit test suite for StarBridge WS63 firmware pure-C modules:
 *              - SLE binary wire frame sizes, builders, and CRC16-CCITT validation
 *              - json_lite extraction, string unescaping, anti-spoofing, and fixed-point formatters
 *              - SS928 UART JSON Line protocol parser & target_nodes decoding
 *              - Web/HTTP trigger command validation
 *              - INA3221 13-bit signed shunt register conversion (20 mOhm & 100 mOhm)
 *              - SHT40 CRC-8, physical unit conversion, and condensation risk logic
 */

#include <stdio.h>
#include <string.h>
#include <math.h>
#include <limits.h>
#include <assert.h>

#include "../common/json/json_lite.h"
#include "../common/protocol/sle_packet.h"
#include "../common/drivers/ina3221.h"
#include "../common/drivers/sht40.h"
#include "../master_controller/protocol/ss928_protocol.h"
#include "../master_controller/control/control_command.h"

static int g_tests_run = 0;

#define RUN_TEST(fn) do { \
    printf("  [TEST] %-44s ... ", #fn); \
    fn(); \
    g_tests_run++; \
    printf("PASS\n"); \
} while (0)

static void test_sle_wire_sizes_and_crc_vector(void)
{
    assert(sizeof(main_status_packet_t) == 68);
    assert(sizeof(remote_light_cmd_packet_t) == 31);
    assert(sizeof(remote_light_ack_packet_t) == 22);
    assert(sizeof(led_sequence_cmd_packet_t) == 37);
    assert(sizeof(remote_node_status_packet_t) == 64);

    /* Standard CRC-16/CCITT-FALSE check value for ASCII "123456789" is 0x29B1 */
    const uint8_t vec[] = "123456789";
    uint16_t crc = sle_calc_crc16(0xFFFFU, vec, 9);
    assert(crc == 0x29B1U);
}

static void test_sle_packet_builders_and_validators(void)
{
    system_status_t st;
    memset(&st, 0, sizeof(st));
    st.uptime_ms = 123456;
    st.power.dc_bus_v = 12.25f;
    st.power.dc_current_a = 0.45f;
    st.env.internal_temp_c = 26.5f;
    st.env.internal_rh = 55.2f;
    st.env.internal_valid = true;
    st.imu.acc_z_mg = 998;
    st.imu.valid = true;
    st.sle_state = SLE_STATE_CONNECTED;
    st.fault_flags = FAULT_NONE;

    main_status_packet_t status_pkt;
    sle_packet_build_status(&status_pkt, 42, &st);
    assert(sle_packet_validate_crc(&status_pkt));
    assert(status_pkt.dc_mv == 12250);
    assert(status_pkt.dc_ma == 450);
    assert(status_pkt.internal_temp_c_x100 == 2650);

    /* Flip 1 bit and verify CRC rejects packet */
    status_pkt.dc_mv ^= 0x0001U;
    assert(!sle_packet_validate_crc(&status_pkt));

    /* Alert packet */
    main_status_packet_t alert_pkt;
    sle_packet_build_alert(&alert_pkt, FAULT_INA3221 | FAULT_DC_LOW, &st);
    assert(sle_packet_validate_crc(&alert_pkt));
    assert(alert_pkt.packet_type == SLE_PACKET_TYPE_ALERT);
    assert(alert_pkt.fault_flags == (FAULT_INA3221 | FAULT_DC_LOW));

    /* LED sequence packet */
    led_sequence_cmd_packet_t seq_pkt;
    sle_packet_build_led_sequence_cmd(&seq_pkt, 1001, 0xCAFEBABEU, 1,
                                      LED_SEQ_CMD_START, 2000, 300, 20000, 0, 1);
    assert(sle_packet_validate_led_sequence_cmd(&seq_pkt));
    seq_pkt.period_ms = 3000;
    assert(!sle_packet_validate_led_sequence_cmd(&seq_pkt));

    /* Remote light command packet */
    remote_light_cmd_packet_t light_pkt;
    sle_packet_build_remote_light_cmd(&light_pkt, 7, 1, REMOTE_LIGHT_MODE_BLINK,
                                      10, 30, 5000, 0, 0, 50);
    assert(sle_packet_validate_remote_light_cmd(&light_pkt));
    light_pkt.magic = 0;
    assert(!sle_packet_validate_remote_light_cmd(&light_pkt));
}

static void test_json_lite_parsing_and_anti_spoofing(void)
{
    /* Key appearing inside a string value must NOT spoof an actual key */
    const char *json =
        "{\"type\":\"sequence_start\",\"note\":\"fake \\\"seconds\\\": 999\","
        "\"seconds\":2,\"neg\":-45,\"big\":9999999999999}";

    char type[32];
    char note[64];
    int32_t seconds = 0;
    int32_t neg = 0;
    int32_t big = 0;

    assert(json_lite_get_string(json, "type", type, sizeof(type)));
    assert(strcmp(type, "sequence_start") == 0);

    assert(json_lite_get_string(json, "note", note, sizeof(note)));
    assert(strcmp(note, "fake \"seconds\": 999") == 0);

    assert(json_lite_get_int(json, "seconds", &seconds));
    assert(seconds == 2);

    assert(json_lite_get_int(json, "neg", &neg));
    assert(neg == -45);

    /* Overflow must be rejected */
    assert(!json_lite_get_int(json, "big", &big));
}

static void test_json_lite_fixed_point_formatters(void)
{
    char buf[24];

    json_lite_format_fixed_1(buf, sizeof(buf), -5);
    assert(strcmp(buf, "-0.5") == 0);

    json_lite_format_fixed_2(buf, sizeof(buf), -5);
    assert(strcmp(buf, "-0.05") == 0);

    json_lite_format_fixed_3(buf, sizeof(buf), 12045);
    assert(strcmp(buf, "12.045") == 0);

    /* INT32_MIN must not trigger signed overflow UB */
    json_lite_format_fixed_2(buf, sizeof(buf), INT32_MIN);
    assert(buf[0] == '-');
}

static void test_ss928_protocol_parser(void)
{
    const char *start_line =
        "{\"type\":\"sequence_start\",\"seq\":12,\"task_id\":\"task_2026_01\","
        "\"src\":\"ss928\",\"dst\":\"ws63_master\",\"timestamp\":1782360000100,"
        "\"data\":{\"target_nodes\":[\"node_001\",\"node_003\",\"broadcast\"],"
        "\"mode\":1,\"seconds\":2,\"duration\":20,\"extraction_mode\":1,"
        "\"led_period_ms\":2000,\"led_on_ms\":300,\"led_start_delay_ms\":50}}";

    ss928_sequence_cmd_t cmd;
    assert(ss928_protocol_parse_sequence_start(start_line, &cmd));
    assert(cmd.seq == 12);
    assert(strcmp(cmd.task_id, "task_2026_01") == 0);
    assert(cmd.seconds == 2);
    assert(cmd.duration == 20);
    assert(cmd.extraction_mode == 1);
    assert(cmd.led_period_ms == 2000);
    assert(cmd.led_on_ms == 300);
    assert(cmd.led_start_delay_ms == 50);
    assert(cmd.target_node_count == 3);
    assert(cmd.target_node_ids[0] == 1);
    assert(cmd.target_node_ids[1] == 3);
    assert(cmd.target_node_ids[2] == 0xFFFFU);

    const char *stop_line =
        "{\"type\":\"sequence_stop\",\"seq\":13,\"task_id\":\"task_2026_01\","
        "\"data\":{\"reason\":\"manual_stop\"}}";
    ss928_sequence_cmd_t stop_cmd;
    assert(ss928_protocol_parse_sequence_stop(stop_line, &stop_cmd));
    assert(stop_cmd.seq == 13);
    assert(strcmp(stop_cmd.task_id, "task_2026_01") == 0);

    uint32_t h1 = ss928_protocol_task_hash("task_2026_01");
    uint32_t h2 = ss928_protocol_task_hash("task_2026_01");
    assert(h1 != 0 && h1 == h2);
}

static void test_control_command_validation(void)
{
    const char *good_json =
        "{\"target_node_id\":1,\"mode\":\"blink\",\"freq_hz\":10,"
        "\"on_time_ms\":30,\"duration_ms\":5000,\"start_delay_ms\":0,\"duty_percent\":30}";
    user_trigger_cmd_t cmd;
    char err[64];
    assert(control_command_parse_json(good_json, &cmd));
    assert(control_command_validate(&cmd, err, sizeof(err)));

    /* on_time_ms (200ms) > period_ms (100ms at 10Hz) must fail validation */
    cmd.on_time_ms = 200;
    assert(!control_command_validate(&cmd, err, sizeof(err)));
}

static void test_ina3221_register_conversions(void)
{
    /* Bus voltage: 12.000 V -> 1500 LSBs of 8 mV -> raw = 1500 << 3 = 12000 */
    uint16_t raw_12v = (uint16_t)(1500U << 3);
    assert(ina3221_calc_bus_mv(raw_12v) == 12000);
    assert(fabsf(ina3221_calc_bus_v(raw_12v) - 12.0f) < 0.001f);

    /* Shunt voltage: 50 counts * 40 uV = 2000 uV = 2 mV.
     * Register stores signed counts in bits [15:3], so raw = 50 * 8 = 400.
     * Master CH1 (20 mOhm): 2000 uV / 20 mOhm = 100 mA (0.100 A).
     * Remote CH1 solar (100 mOhm): 2000 uV / 100 mOhm = 20 mA (0.020 A). */
    int16_t raw_shunt = (int16_t)(50 * 8);
    assert(ina3221_calc_shunt_ma(raw_shunt, 20) == 100);
    assert(fabsf(ina3221_calc_current_a(raw_shunt, 20) - 0.100f) < 0.0005f);

    assert(ina3221_calc_shunt_ma(raw_shunt, 100) == 20);
    assert(fabsf(ina3221_calc_current_a(raw_shunt, 100) - 0.020f) < 0.0005f);

    /* Negative discharge current */
    int16_t raw_neg = (int16_t)(-50 * 8);
    assert(ina3221_calc_shunt_ma(raw_neg, 20) == -100);
}

static void test_sht40_crc_and_condensation(void)
{
    /* Sensirion SHT4x datasheet CRC-8 example: 0xBEEF -> 0x92 */
    const uint8_t example[2] = { 0xBE, 0xEF };
    assert(sht40_crc8(example, 2) == 0x92U);

    /* Build a valid 6-byte frame at mid-scale */
    uint8_t frame[6] = { 0x66, 0x66, 0, 0x80, 0x00, 0 };
    frame[2] = sht40_crc8(&frame[0], 2);
    frame[5] = sht40_crc8(&frame[3], 2);

    float t = 0.0f, rh = 0.0f;
    assert(sht40_parse_raw_frame(frame, &t, &rh));
    assert(t > 24.0f && t < 26.0f);
    assert(rh > 56.0f && rh < 57.0f);

    /* Corrupt CRC */
    frame[5] ^= 0xFFU;
    assert(!sht40_parse_raw_frame(frame, &t, &rh));

    /* Condensation risk: 30C @ 70% RH -> dew point ≈ 24C.
     * External wall at 20C (<= 24+2) should trigger risk; external at 30C should not. */
    assert(sht40_eval_condensation_risk(30.0f, 70.0f, true, 20.0f) == true);
    assert(sht40_eval_condensation_risk(30.0f, 70.0f, true, 30.0f) == false);
    assert(sht40_eval_condensation_risk(25.0f, 88.0f, false, 0.0f) == true);
}

int main(void)
{
    printf("Running StarBridge WS63 Firmware Host Unit Tests:\n");
    RUN_TEST(test_sle_wire_sizes_and_crc_vector);
    RUN_TEST(test_sle_packet_builders_and_validators);
    RUN_TEST(test_json_lite_parsing_and_anti_spoofing);
    RUN_TEST(test_json_lite_fixed_point_formatters);
    RUN_TEST(test_ss928_protocol_parser);
    RUN_TEST(test_control_command_validation);
    RUN_TEST(test_ina3221_register_conversions);
    RUN_TEST(test_sht40_crc_and_condensation);
    printf("All %d test suites passed!\n", g_tests_run);
    return 0;
}
