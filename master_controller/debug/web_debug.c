/**
 * Copyright (c) 2026 Arctic2520
 * SPDX-License-Identifier: MIT
 *
 * Description: Web debug panel — HTML page and JSON APIs.
 *              Allows hardware diagnostics without UART0 serial connection.
 */

#include <stdio.h>
#include <string.h>
#include "web_debug.h"
#include "ina3221.h"
#include "sht40.h"
#include "bmi270_port.h"
#include "sensor_manager.h"
#include "board_bmh63_pins.h"
#include "soc_osal.h"
#include "i2c.h"
#include "errcode.h"

static const char g_debug_html[] =
    "<!doctype html><html><head><meta charset=\"utf-8\">"
    "<title>StarBridge Master Debug</title>"
    "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
    "<style>"
    "body{font-family:Arial,sans-serif;margin:16px;background:#f6f7fb;}"
    ".card{background:#fff;border-radius:10px;padding:12px;margin:10px 0;box-shadow:0 1px 5px #ccc;}"
    ".ok{color:green;font-weight:bold}.bad{color:red;font-weight:bold}.warn{color:#c77b00;font-weight:bold}"
    "pre{white-space:pre-wrap;background:#111;color:#0f0;padding:10px;border-radius:8px;overflow:auto;}"
    "button{padding:8px 12px;margin:4px;border:0;border-radius:6px;background:#1677ff;color:#fff;cursor:pointer;}"
    "</style></head><body>"
    "<h2>StarBridge Master Debug</h2>"
    "<p><a href=\"/\">Back to Main</a></p>"
    "<div class=\"card\"><h3>Quick Actions</h3>"
    "<button onclick=\"refreshDebug()\">Refresh Debug</button>"
    "<button onclick=\"runSelfTest()\">Run Self Test</button>"
    "</div>"
    "<div class=\"card\"><h3>Summary</h3><div id=\"summary\">Loading...</div></div>"
    "<div class=\"card\"><h3>Debug JSON</h3><pre id=\"raw\">Loading...</pre></div>"
    "<script>"
    "async function refreshDebug(){"
    "try{"
    "const r=await fetch('/api/debug');"
    "const d=await r.json();"
    "document.getElementById('raw').textContent=JSON.stringify(d,null,2);"
    "let html='';"
    "html+='<b>I2C</b><br>';"
    "html+='INA3221 0x40: '+(d.i2c.addr_0x40_ina3221?'<span class=\"ok\">FOUND</span>':'<span class=\"bad\">MISS</span>')+'<br>';"
    "html+='SHT40 0x44: '+(d.i2c.addr_0x44_sht40?'<span class=\"ok\">FOUND</span>':'<span class=\"bad\">MISS</span>')+'<br>';"
    "html+='BMI270 0x68/0x69: '+((d.i2c.addr_0x68_bmi270||d.i2c.addr_0x69_bmi270_alt)?'<span class=\"ok\">FOUND</span>':'<span class=\"bad\">MISS</span>')+'<br><br>';"
    "html+='<b>INA3221</b><br>';"
    "html+='ID OK: '+(d.ina3221.id_ok?'<span class=\"ok\">true</span>':'<span class=\"bad\">false</span>')+'<br>';"
    "html+='MFG: '+d.ina3221.mfg_id+' DIE: '+d.ina3221.die_id+' CONFIG: '+d.ina3221.config+'<br>';"
    "html+='CH1 raw: '+d.ina3221.ch1_bus_raw+' / '+d.ina3221.ch1_shunt_raw+' = '+d.ina3221.ch1_mv+'mV / '+d.ina3221.ch1_ma+'mA<br>';"
    "html+='CH2 raw: '+d.ina3221.ch2_bus_raw+' / '+d.ina3221.ch2_shunt_raw+' = '+d.ina3221.ch2_mv+'mV / '+d.ina3221.ch2_ma+'mA<br>';"
    "html+='CH3 raw: '+d.ina3221.ch3_bus_raw+' / '+d.ina3221.ch3_shunt_raw+' = '+d.ina3221.ch3_mv+'mV / '+d.ina3221.ch3_ma+'mA<br>';"
    "html+='Error: '+d.ina3221.last_error+'<br><br>';"
    "html+='<b>BMI270</b><br>';"
    "html+='Probe OK: '+(d.bmi270.probe_ok?'<span class=\"ok\">true</span>':'<span class=\"bad\">false</span>')+'<br>';"
    "html+='Full Init: '+(d.bmi270.fully_initialized?'<span class=\"ok\">true</span>':'<span class=\"warn\">false</span>')+'<br>';"
    "html+='Chip ID: '+d.bmi270.chip_id+' IntStatus: '+d.bmi270.internal_status+' Rslt: '+d.bmi270.last_rslt+'<br>';"
    "html+='Error: '+d.bmi270.last_error+'<br><br>';"
    "html+='<b>SHT40</b> (Ext pins: SCL=GPIO'+d.sht40.external_scl_gpio+', SDA=GPIO'+d.sht40.external_sda_gpio+')<br>';"
    "html+='Internal: i2c='+(d.sht40.internal_i2c_ok?'<span class=\"ok\">OK</span>':'<span class=\"bad\">FAIL</span>')+', valid='+(d.sht40.internal_valid?'<span class=\"ok\">OK</span>':'<span class=\"bad\">FAIL</span>')+'<br>';"
    "html+='External: i2c='+(d.sht40.external_i2c_ok?'<span class=\"ok\">OK</span>':'<span class=\"bad\">FAIL</span>')+', valid='+(d.sht40.external_valid?'<span class=\"ok\">OK</span>':'<span class=\"warn\">MISS</span>')+'<br><br>';"
    "html+='<b>Faults</b><br>';"
    "html+='Raw: '+d.faults.raw+'<br>';"
    "html+='Decoded: '+d.faults.decoded.join(', ')+'<br>';"
    "document.getElementById('summary').innerHTML=html;"
    "}catch(e){document.getElementById('summary').innerText='Load failed: '+e;}"
    "}"
    "async function runSelfTest(){"
    "const r=await fetch('/api/selftest',{method:'POST'});"
    "const t=await r.text();"
    "alert(t);"
    "refreshDebug();"
    "}"
    "setInterval(refreshDebug,3000);"
    "refreshDebug();"
    "</script></body></html>";

uint32_t web_debug_build_page_html(char *buf, uint32_t buf_len)
{
    if (buf == NULL || buf_len == 0) {
        return 0;
    }
    uint32_t len = (uint32_t)(sizeof(g_debug_html) - 1);
    if (len >= buf_len) {
        len = buf_len - 1;
    }
    memcpy(buf, g_debug_html, len);
    buf[len] = '\0';
    return len;
}

static void append_fault(char *buf, uint32_t buf_len, uint32_t *offset,
                         bool *first, const char *name)
{
    if (*offset >= buf_len) return;
    int ret = snprintf(buf + *offset, buf_len - *offset,
                       "%s\"%s\"", *first ? "" : ",", name);
    if (ret > 0) {
        *offset += (uint32_t)ret;
        *first = false;
    }
}

static bool i2c_probe_ina3221(uint16_t *mfg_id_out)
{
    uint8_t reg = 0xFE;
    uint8_t rx[2] = { 0 };
    i2c_data_t data = { .send_buf = &reg, .send_len = 1, .receive_buf = rx, .receive_len = 2 };
    errcode_t ret = uapi_i2c_master_writeread(I2C_BUS_INNER, 0x40, &data);
    if (ret == ERRCODE_SUCC) {
        uint16_t mfg = (uint16_t)(((uint16_t)rx[0] << 8) | rx[1]);
        if (mfg_id_out != NULL) *mfg_id_out = mfg;
        return (mfg == 0x5449U);
    }
    return false;
}

static bool i2c_probe_sht40(void)
{
    float t = 0.0f;
    float rh = 0.0f;
    return sht40_read(SHT40_BUS_INTERNAL, &t, &rh);
}

static bool i2c_probe_bmi270(uint8_t addr, uint8_t *chip_id_out)
{
    uint8_t reg = 0x00;
    uint8_t rx[1] = { 0 };
    i2c_data_t data = { .send_buf = &reg, .send_len = 1, .receive_buf = rx, .receive_len = 1 };
    errcode_t ret = uapi_i2c_master_writeread(I2C_BUS_INNER, addr, &data);
    if (chip_id_out != NULL) *chip_id_out = rx[0];
    return (ret == ERRCODE_SUCC && rx[0] == 0x24U);
}

uint32_t web_debug_build_faults_json(char *buf, uint32_t buf_len)
{
    if (buf == NULL || buf_len == 0) return 0;
    uint32_t flags = sensor_manager_get_faults();
    uint32_t off = 0;
    bool first = true;

    off += (uint32_t)snprintf(buf + off, buf_len - off,
                              "{\"raw\":\"0x%08lX\",\"decoded\":[",
                              (unsigned long)flags);

    if (flags & FAULT_WIFI_DISCONNECTED)   append_fault(buf, buf_len, &off, &first, "WIFI_DISCONNECTED");
    if (flags & FAULT_WIFI_SERVER_ERROR)   append_fault(buf, buf_len, &off, &first, "WIFI_SERVER_ERROR");
    if (flags & FAULT_SLE_DISCONNECTED)    append_fault(buf, buf_len, &off, &first, "SLE_DISCONNECTED");
    if (flags & FAULT_SLE_REMOTE_NO_ACK)   append_fault(buf, buf_len, &off, &first, "SLE_REMOTE_NO_ACK");
    if (flags & FAULT_DC_LOW)              append_fault(buf, buf_len, &off, &first, "DC_LOW");
    if (flags & FAULT_UPS_LOW)             append_fault(buf, buf_len, &off, &first, "UPS_LOW");
    if (flags & FAULT_SYS3V3_LOW)          append_fault(buf, buf_len, &off, &first, "SYS3V3_LOW");
    if (flags & FAULT_POWER_OVER_CURRENT)  append_fault(buf, buf_len, &off, &first, "POWER_OVER_CURRENT");
    if (flags & FAULT_SHT40_INTERNAL)      append_fault(buf, buf_len, &off, &first, "SHT40_INTERNAL");
    if (flags & FAULT_SHT40_EXTERNAL)      append_fault(buf, buf_len, &off, &first, "SHT40_EXTERNAL");
    if (flags & FAULT_BMI270)              append_fault(buf, buf_len, &off, &first, "BMI270");
    if (flags & FAULT_CONDENSATION_RISK)   append_fault(buf, buf_len, &off, &first, "CONDENSATION_RISK");
    if (flags & FAULT_IMU_SHOCK)           append_fault(buf, buf_len, &off, &first, "IMU_SHOCK");
    if (flags & FAULT_IMU_TILT)            append_fault(buf, buf_len, &off, &first, "IMU_TILT");
    if (flags & FAULT_REMOTE_LIGHT_BUSY)   append_fault(buf, buf_len, &off, &first, "REMOTE_LIGHT_BUSY");
    if (flags & FAULT_REMOTE_CMD_INVALID)  append_fault(buf, buf_len, &off, &first, "REMOTE_CMD_INVALID");
    if (flags & FAULT_LED_GPIO)            append_fault(buf, buf_len, &off, &first, "LED_GPIO");
    if (flags & FAULT_INA3221)             append_fault(buf, buf_len, &off, &first, "INA3221");

    off += (uint32_t)snprintf(buf + off, buf_len - off, "]}");
    return off;
}

uint32_t web_debug_build_i2c_scan_json(char *buf, uint32_t buf_len)
{
    if (buf == NULL || buf_len == 0) return 0;

    uint16_t ina_mfg = 0;
    uint8_t bmi68_id = 0, bmi69_id = 0;
    bool a40 = i2c_probe_ina3221(&ina_mfg);
    bool a44 = i2c_probe_sht40();
    bool a68 = i2c_probe_bmi270(0x68, &bmi68_id);
    bool a69 = i2c_probe_bmi270(0x69, &bmi69_id);

    return (uint32_t)snprintf(buf, buf_len,
        "{\"ok\":true,"
        "\"addr_0x40_ina3221\":%s,\"ina3221_mfg_id\":\"0x%04X\","
        "\"addr_0x44_sht40\":%s,"
        "\"addr_0x68_bmi270\":%s,\"bmi270_0x68_chip_id\":\"0x%02X\","
        "\"addr_0x69_bmi270_alt\":%s,\"bmi270_0x69_chip_id\":\"0x%02X\"}",
        a40 ? "true" : "false", ina_mfg,
        a44 ? "true" : "false",
        a68 ? "true" : "false", bmi68_id,
        a69 ? "true" : "false", bmi69_id);
}

uint32_t web_debug_build_ina_raw_json(char *buf, uint32_t buf_len)
{
    if (buf == NULL || buf_len == 0) return 0;
    ina3221_debug_t d;
    memset(&d, 0, sizeof(d));
    (void)ina3221_read_raw_debug(&d);

    return (uint32_t)snprintf(buf, buf_len,
        "{"
        "\"i2c_ok\":%s,"
        "\"id_ok\":%s,"
        "\"mfg_id\":\"0x%04X\","
        "\"die_id\":\"0x%04X\","
        "\"config\":\"0x%04X\","
        "\"ch1_bus_raw\":%u,\"ch1_shunt_raw\":%d,\"ch1_mv\":%ld,\"ch1_ma\":%ld,"
        "\"ch2_bus_raw\":%u,\"ch2_shunt_raw\":%d,\"ch2_mv\":%ld,\"ch2_ma\":%ld,"
        "\"ch3_bus_raw\":%u,\"ch3_shunt_raw\":%d,\"ch3_mv\":%ld,\"ch3_ma\":%ld,"
        "\"last_error\":\"%s\""
        "}",
        d.i2c_ok ? "true" : "false",
        d.id_ok ? "true" : "false",
        d.mfg_id, d.die_id, d.config_reg,
        d.ch1_bus_raw, d.ch1_shunt_raw, (long)d.ch1_mv, (long)d.ch1_ma,
        d.ch2_bus_raw, d.ch2_shunt_raw, (long)d.ch2_mv, (long)d.ch2_ma,
        d.ch3_bus_raw, d.ch3_shunt_raw, (long)d.ch3_mv, (long)d.ch3_ma,
        d.last_error);
}

uint32_t web_debug_build_bmi_debug_json(char *buf, uint32_t buf_len)
{
    if (buf == NULL || buf_len == 0) return 0;
    bmi270_debug_t d;
    memset(&d, 0, sizeof(d));
    (void)bmi270_get_debug_info(&d);

    return (uint32_t)snprintf(buf, buf_len,
        "{"
        "\"probe_ok\":%s,"
        "\"fully_initialized\":%s,"
        "\"data_valid\":%s,"
        "\"chip_id\":\"0x%02X\","
        "\"i2c_addr\":\"0x%02X\","
        "\"internal_status\":\"0x%02X\","
        "\"last_rslt\":%d,"
        "\"last_error\":\"%s\","
        "\"acc_x_mg\":%d,\"acc_y_mg\":%d,\"acc_z_mg\":%d,"
        "\"gyro_x_mdps\":%d,\"gyro_y_mdps\":%d,\"gyro_z_mdps\":%d"
        "}",
        d.probe_ok ? "true" : "false",
        d.fully_initialized ? "true" : "false",
        d.data_valid ? "true" : "false",
        d.chip_id, d.i2c_addr,
        d.internal_status, d.last_rslt,
        d.last_error,
        d.acc_x_mg, d.acc_y_mg, d.acc_z_mg,
        d.gyro_x_mdps, d.gyro_y_mdps, d.gyro_z_mdps);
}

uint32_t web_debug_build_sht40_debug_json(char *buf, uint32_t buf_len)
{
    if (buf == NULL || buf_len == 0) return 0;
    sht40_debug_t d;
    memset(&d, 0, sizeof(d));
    (void)sht40_get_debug_info(&d);

    return (uint32_t)snprintf(buf, buf_len,
        "{"
        "\"external_scl_gpio\":%d,"
        "\"external_sda_gpio\":%d,"
        "\"internal_i2c_ok\":%s,\"internal_crc_ok\":%s,\"internal_valid\":%s,"
        "\"internal_temp_x100\":%ld,\"internal_rh_x100\":%ld,"
        "\"internal_last_error\":\"%s\","
        "\"external_i2c_ok\":%s,\"external_crc_ok\":%s,\"external_valid\":%s,"
        "\"external_temp_x100\":%ld,\"external_rh_x100\":%ld,"
        "\"external_last_error\":\"%s\""
        "}",
        (int)PIN_EXT_SHT40_SCL,
        (int)PIN_EXT_SHT40_SDA,
        d.internal_i2c_ok ? "true" : "false",
        d.internal_crc_ok ? "true" : "false",
        d.internal_valid ? "true" : "false",
        (long)d.internal_temp_x100, (long)d.internal_rh_x100,
        d.internal_last_error,
        d.external_i2c_ok ? "true" : "false",
        d.external_crc_ok ? "true" : "false",
        d.external_valid ? "true" : "false",
        (long)d.external_temp_x100, (long)d.external_rh_x100,
        d.external_last_error);
}

uint32_t web_debug_build_debug_json(char *buf, uint32_t buf_len)
{
    if (buf == NULL || buf_len == 0) return 0;

    ina3221_debug_t ina;
    sht40_debug_t sht;
    bmi270_debug_t bmi;
    char faults_buf[1024];

    memset(&ina, 0, sizeof(ina));
    memset(&sht, 0, sizeof(sht));
    memset(&bmi, 0, sizeof(bmi));
    memset(faults_buf, 0, sizeof(faults_buf));

    (void)ina3221_get_debug_info(&ina);
    (void)sht40_get_debug_info(&sht);
    (void)bmi270_get_debug_info(&bmi);

    uint16_t ina_mfg = 0;
    uint8_t bmi68_id = 0, bmi69_id = 0;
    bool a40 = i2c_probe_ina3221(&ina_mfg);
    bool a44 = i2c_probe_sht40();
    bool a68 = i2c_probe_bmi270(0x68, &bmi68_id);
    bool a69 = i2c_probe_bmi270(0x69, &bmi69_id);

    (void)web_debug_build_faults_json(faults_buf, sizeof(faults_buf));

    system_status_t sys;
    memset(&sys, 0, sizeof(sys));
    (void)sensor_manager_get_status_snapshot(&sys);

    return (uint32_t)snprintf(buf, buf_len,
        "{"
        "\"uptime_ms\":%lu,"
        "\"i2c\":{"
            "\"addr_0x40_ina3221\":%s,"
            "\"addr_0x44_sht40\":%s,"
            "\"addr_0x68_bmi270\":%s,"
            "\"addr_0x69_bmi270_alt\":%s"
        "},"
        "\"ina3221\":{"
            "\"i2c_ok\":%s,\"id_ok\":%s,"
            "\"mfg_id\":\"0x%04X\",\"die_id\":\"0x%04X\",\"config\":\"0x%04X\","
            "\"ch1_bus_raw\":%u,\"ch1_shunt_raw\":%d,\"ch1_mv\":%ld,\"ch1_ma\":%ld,"
            "\"ch2_bus_raw\":%u,\"ch2_shunt_raw\":%d,\"ch2_mv\":%ld,\"ch2_ma\":%ld,"
            "\"ch3_bus_raw\":%u,\"ch3_shunt_raw\":%d,\"ch3_mv\":%ld,\"ch3_ma\":%ld,"
            "\"last_error\":\"%s\""
        "},"
        "\"sht40\":{"
            "\"external_scl_gpio\":%d,\"external_sda_gpio\":%d,"
            "\"internal_i2c_ok\":%s,\"internal_crc_ok\":%s,\"internal_valid\":%s,"
            "\"internal_temp_x100\":%ld,\"internal_rh_x100\":%ld,\"internal_last_error\":\"%s\","
            "\"external_i2c_ok\":%s,\"external_crc_ok\":%s,\"external_valid\":%s,"
            "\"external_temp_x100\":%ld,\"external_rh_x100\":%ld,\"external_last_error\":\"%s\""
        "},"
        "\"bmi270\":{"
            "\"probe_ok\":%s,\"fully_initialized\":%s,\"data_valid\":%s,"
            "\"chip_id\":\"0x%02X\",\"i2c_addr\":\"0x%02X\",\"internal_status\":\"0x%02X\","
            "\"last_rslt\":%d,\"last_error\":\"%s\","
            "\"acc_x_mg\":%d,\"acc_y_mg\":%d,\"acc_z_mg\":%d,"
            "\"gyro_x_mdps\":%d,\"gyro_y_mdps\":%d,\"gyro_z_mdps\":%d"
        "},"
        "\"sle\":{"
            "\"state\":%u,\"connected\":%s,"
            "\"last_cmd_seq\":%lu,\"last_ack_seq\":%lu"
        "},"
        "\"faults\":%s"
        "}",
        (unsigned long)sys.uptime_ms,
        a40 ? "true" : "false", a44 ? "true" : "false",
        a68 ? "true" : "false", a69 ? "true" : "false",
        ina.i2c_ok ? "true" : "false", ina.id_ok ? "true" : "false",
        ina.mfg_id, ina.die_id, ina.config_reg,
        ina.ch1_bus_raw, ina.ch1_shunt_raw, (long)ina.ch1_mv, (long)ina.ch1_ma,
        ina.ch2_bus_raw, ina.ch2_shunt_raw, (long)ina.ch2_mv, (long)ina.ch2_ma,
        ina.ch3_bus_raw, ina.ch3_shunt_raw, (long)ina.ch3_mv, (long)ina.ch3_ma,
        ina.last_error,
        (int)PIN_EXT_SHT40_SCL, (int)PIN_EXT_SHT40_SDA,
        sht.internal_i2c_ok ? "true" : "false", sht.internal_crc_ok ? "true" : "false", sht.internal_valid ? "true" : "false",
        (long)sht.internal_temp_x100, (long)sht.internal_rh_x100, sht.internal_last_error,
        sht.external_i2c_ok ? "true" : "false", sht.external_crc_ok ? "true" : "false", sht.external_valid ? "true" : "false",
        (long)sht.external_temp_x100, (long)sht.external_rh_x100, sht.external_last_error,
        bmi.probe_ok ? "true" : "false", bmi.fully_initialized ? "true" : "false", bmi.data_valid ? "true" : "false",
        bmi.chip_id, bmi.i2c_addr, bmi.internal_status,
        bmi.last_rslt, bmi.last_error,
        bmi.acc_x_mg, bmi.acc_y_mg, bmi.acc_z_mg,
        bmi.gyro_x_mdps, bmi.gyro_y_mdps, bmi.gyro_z_mdps,
        (unsigned int)sys.sle_state,
        (sys.sle_state == SLE_STATE_CONNECTED) ? "true" : "false",
        (unsigned long)sys.last_cmd_seq,
        (unsigned long)sys.remote_last_ack_seq,
        faults_buf);
}

bool web_debug_run_selftest(char *rsp_buf, uint32_t rsp_len)
{
    ina3221_debug_t ina;
    sht40_debug_t sht;
    bmi270_debug_t bmi;

    memset(&ina, 0, sizeof(ina));
    memset(&sht, 0, sizeof(sht));
    memset(&bmi, 0, sizeof(bmi));

    bool ina_ok = ina3221_read_raw_debug(&ina);
    (void)ina3221_get_debug_info(&ina);

    float t = 0.0f;
    float rh = 0.0f;
    (void)sht40_read(SHT40_BUS_INTERNAL, &t, &rh);
    (void)sht40_read(SHT40_BUS_EXTERNAL, &t, &rh);
    (void)sht40_get_debug_info(&sht);
    (void)bmi270_get_debug_info(&bmi);

    if (rsp_buf != NULL && rsp_len > 0) {
        snprintf(rsp_buf, rsp_len,
            "{\"ok\":true,"
            "\"ina_ok\":%s,"
            "\"bmi_probe_ok\":%s,"
            "\"sht40_internal\":%s,"
            "\"sht40_external\":%s}",
            ina_ok ? "true" : "false",
            bmi.probe_ok ? "true" : "false",
            sht.internal_valid ? "true" : "false",
            sht.external_valid ? "true" : "false");
    }

    return true;
}
