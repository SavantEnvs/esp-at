/* Known-answer tests for the web config server (at_web_server_cmd.c), built with normal flags and
 * run by mayhem/test.sh: one session through AT+WEBSERVER and the HTTP routes, checking the exact
 * JSON responses and the "+WEBSERVERRSP" messages sent to the host MCU.
 * Prints "RESULT passed=<n> failed=<n>". */
#include <stdio.h>
#include <string.h>
#include "mock_web.h"
#include "mock_net.h"

bool esp_at_web_server_cmd_register(void);
void at_web_update_sta_got_ip_flag(bool flag);
static int passed, failed;

static int route(const char *uri)
{
    for (int i = 0; i < g_web.nroutes; i++) if (strcmp(g_web.routes[i].uri, uri) == 0) return i;
    return -1;
}

static void expect(const char *name, bool ok)
{
    if (ok) { passed++; printf("PASS %s\n", name); }
    else { failed++; printf("FAIL %s (resp=%s mcu=%s)\n", name, g_web.resp, g_web.mcu); }
}

static esp_err_t req(const char *uri, const char *body, const char *hdr)
{
    g_web.mcu_len = 0; g_web.mcu[0] = 0;
    return mock_web_request(route(uri), strlen(body), (const uint8_t *)body, strlen(body), 7, hdr ? hdr : "", hdr ? strlen(hdr) : 0, hdr != NULL);
}

int main(void)
{
    mock_web_reset();
    mock_net_reset();
    esp_at_web_server_cmd_register();
    g_web.mode = WIFI_MODE_APSTA;
    g_web.para[0] = 1; g_web.para[1] = 80; g_web.para[2] = 70; g_web.npara = 3;
    expect("webserver_bad_timeout_rejected", g_web.cmds[0].at_setupCmd(3) == ESP_AT_RESULT_CODE_ERROR && g_web.nroutes == 0);
    g_web.para[2] = 30;
    expect("webserver_start", g_web.cmds[0].at_setupCmd(3) == ESP_AT_RESULT_CODE_OK && g_web.nroutes == 8);

    req("/getversion", "", NULL);
    expect("getversion", strcmp(g_web.resp, "{\"version\":\"1.0\"}") == 0);

    req("/setstainfo", "{\"ssid\":\"0123456789abcdef0123456789abcdefX\",\"password\":\"p\"}", NULL);
    expect("setstainfo_long_ssid_rejected", strcmp(g_web.resp, "{\"state\": 1}") == 0 && g_web.mcu_len == 0);

    req("/setstainfo", "{\"ssid\":\"home/\\\"net\",\"password\":\"secret12\"}", NULL);
    expect("setstainfo_connects", strcmp(g_web.resp, "{\"state\": 0}") == 0 && strcmp(g_web.mcu, "+WEBSERVERRSP:1\r\n") == 0
           && g_web.timer_live);

    req("/getstainfo", "", NULL);
    expect("getstainfo_connecting", strcmp(g_web.resp,
           "{\"state\":0,\"sta_ssid\":\"home\\/\\\"net\",\"sta_password\":\"secret12\",\"message\":\"connecting\"}") == 0);

    at_web_update_sta_got_ip_flag(true);
    g_web.timer_cb(NULL);
    req("/getstainfo", "", NULL);
    expect("getstainfo_connected", strcmp(g_web.resp,
           "{\"state\":1,\"sta_ssid\":\"home\\/\\\"net\",\"sta_password\":\"secret12\",\"message\":\"connect OK\"}") == 0
           && !g_web.timer_live);

    req("/getresult", "received=1", NULL);
    expect("getresult_ack", strcmp(g_web.resp, "{\"state\": 0}") == 0 && strcmp(g_web.mcu, "+WEBSERVERRSP:2\r\n") == 0);

    req("/getstainfo", "", NULL);
    expect("getstainfo_cleared", strcmp(g_web.resp,
           "{\"state\":0,\"sta_ssid\":\"\",\"sta_password\":\"\",\"message\":\"waiting config\"}") == 0);

    memcpy(g_web.aps[0].ssid, "cafe", 5); g_web.aps[0].rssi = -40; g_web.aps[0].authmode = WIFI_AUTH_WPA2_PSK;
    memcpy(g_web.aps[1].ssid, "a\"b", 4); g_web.aps[1].rssi = -70; g_web.aps[1].authmode = WIFI_AUTH_OPEN;
    g_web.naps = 2;
    req("/getaprecord", "", NULL);
    expect("getaprecord", strcmp(g_web.resp,
           "{\"state\":0,\"message\":\"scan done\",\"aplist\":[{\"ssid\":\"cafe\",\"auth_mode\":3},{\"ssid\":\"a\\\"b\",\"auth_mode\":0}]}") == 0);

    req("/getotainfo", "", NULL);
    expect("getotainfo", strcmp(g_web.resp,
           "{\"state\":0,\"fw_version\":\"v5.0.0.0-host\",\"at_core_version\":\"4.1.0.0\",\"partitions\":[\"ota\",\"client_ca\"]}") == 0);

    req("/setotadata", "\xE9" "firmware-image", "ota");
    expect("ota_upload_ok", strcmp(g_web.resp, "{\"state\": 0}") == 0 && strcmp(g_web.mcu, "+WEBSERVERRSP:3\r\n+WEBSERVERRSP:4\r\n") == 0);

    req("/setotadata", "not-an-image", "ota");
    expect("ota_upload_invalid_image", strcmp(g_web.resp, "{\"state\": 1}") == 0 && strcmp(g_web.mcu, "+WEBSERVERRSP:3\r\n+WEBSERVERRSP:5\r\n") == 0);

    req("/setotadata", "-----BEGIN CERTIFICATE-----", "client_ca");
    expect("partition_upload_ok", strcmp(g_web.resp, "{\"state\": 0}") == 0 && strcmp(g_web.mcu, "+WEBSERVERRSP:3\r\n+WEBSERVERRSP:4\r\n") == 0);

    req("/setotadata", "data", "no_such_partition");
    expect("partition_upload_unknown", strcmp(g_web.resp, "{\"state\": 1}") == 0 && strcmp(g_web.mcu, "+WEBSERVERRSP:3\r\n+WEBSERVERRSP:5\r\n") == 0);

    mock_net_reset();
    g_web.npara = 1; g_web.para[0] = 0;
    expect("webserver_stop", g_web.cmds[0].at_setupCmd(1) == ESP_AT_RESULT_CODE_OK && g_web.nroutes == 0);

    printf("RESULT passed=%d failed=%d\n", passed, failed);
    return failed ? 1 : 0;
}
