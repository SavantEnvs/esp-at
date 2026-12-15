/* Fuzz the ESP-AT web config server (components/at/src/at_web_server_cmd.c): the HTTP API a phone
 * or browser on the softAP uses to hand the module Wi-Fi credentials and firmware.
 *
 * Each input starts the server the way the host MCU does, with AT+WEBSERVER=1,80,<timeout>
 * (through the command table esp_at_web_server_cmd_register() registers), then sends up to 8 HTTP
 * requests to the routes the server registered (/getversion, /getstainfo, /setstainfo, /getresult,
 * /getaprecord, /getotainfo, /setotadata, /), and stops it with AT+WEBSERVER=0. The scanned access
 * points (their SSIDs are broadcast by anyone nearby) also come from the input.
 *
 * Input layout:
 *   [mode][timeout][n_aps] n_aps x {[ssid_len][ssid][rssi][auth][bssid x6]}
 *   then requests: [route][flags][hdr_len][hdr][len_hi][len_lo][chunk][body ...]
 *     flags bit0: send an "Object" header (selects the /setotadata partition)
 *     flags bit1: after the request, the station got an IP; fire the server's poll timer
 *
 * The upstream file is included so its file-scope state (connection status, credentials, fail
 * list) can be reset before every input; nothing in it is modified. Kept on purpose: the function-
 * local statics `connect_count` (the poll timer only fires with an IP, which resets it to 1) and
 * `s_connect_success_flag` in at_web_start_scan_filter(). */
#include "../../components/at/src/at_web_server_cmd.c"
#include "mock_web.h"
#include "mock_net.h"

static uint8_t run_cmd(int32_t a, int32_t b, int32_t c, int n)
{
    g_web.para[0] = a; g_web.para[1] = b; g_web.para[2] = c; g_web.npara = n;
    return g_web.cmds[0].at_setupCmd((uint8_t)n);
}

static void reset_server_state(void)
{
    stop_scan_filter();
    memset(&s_wifi_sta_connection_info, 0, sizeof s_wifi_sta_connection_info);
    memset(&s_wifi_sta_connect_config, 0, sizeof s_wifi_sta_connect_config);
    memset(s_mobile_phone_mac, 0, sizeof s_mobile_phone_mac);
    s_sta_got_ip_flag = false;
    s_at_web_wifi_reconnect_timeout = ESP_AT_WEB_WIFI_MAX_RECONNECT_TIMEOUT;
    s_wifi_sta_connect_timer_handler = NULL;
    s_wifi_sta_connect_event_group = NULL;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    size_t p = 0;
    if (size < 3) return -1;
    mock_web_reset();
    mock_net_reset();
    reset_server_state();
    if (!g_web.cmds) esp_at_web_server_cmd_register();

    g_web.mode = (wifi_mode_t)(data[p++] & 3);
    int32_t timeout = ESP_AT_WEB_WIFI_MIN_RECONNECT_TIMEOUT + data[p++] % 40;
    int naps = data[p++] % (MOCK_MAX_APS + 1);
    for (int i = 0; i < naps; i++) {
        if (p >= size) break;
        wifi_ap_record_t *ap = &g_web.aps[g_web.naps];
        size_t sl = data[p++] % 33;
        if (size - p < sl + 8) break;
        memcpy(ap->ssid, data + p, sl); p += sl;
        ap->rssi = (int8_t)data[p++];
        ap->authmode = (wifi_auth_mode_t)(data[p++] & 3);
        memcpy(ap->bssid, data + p, 6); p += 6;
        g_web.naps++;
    }

    if (run_cmd(1, 80, timeout, 3) != ESP_AT_RESULT_CODE_OK) return 0;
    for (int req = 0; req < 8 && size - p >= 6; req++) {
        int route = data[p++] % g_web.nroutes;
        uint8_t flags = data[p++];
        size_t hl = data[p++];
        if (hl > size - p) hl = size - p;
        const char *hdr = (const char *)(data + p); p += hl;
        if (size - p < 3) break;
        size_t len = ((size_t)data[p] << 8) | data[p + 1]; p += 2;
        size_t chunk = data[p++];
        size_t avail = size - p < len ? size - p : len;
        mock_web_request(route, len, data + p, avail, chunk, hdr, hl, flags & 1);
        p += avail;
        if ((flags & 2) && g_web.timer_live && g_web.timer_cb) {
            at_web_update_sta_got_ip_flag(true);
            g_web.timer_cb(NULL);
        }
    }
    mock_net_reset();
    run_cmd(0, 0, 0, 1);
    return 0;
}
