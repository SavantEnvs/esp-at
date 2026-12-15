/* Known-answer tests for the OTA commands (at_ota_cmd.c), built with normal flags and run by
 * mayhem/test.sh: AT+CIPFWVER? and AT+CIUPDATE against scripted OTA-server responses, checking the
 * exact AT output. Prints "RESULT passed=<n> failed=<n>". */
#include <stdio.h>
#include <string.h>
#include "esp_at.h"
#include "mock_http.h"
#include "mock_web.h"
#include "mock_net.h"

bool esp_at_ota_cmd_register(void);
static int passed, failed;

static void expect(const char *name, uint8_t rc, uint8_t want_rc, const char *want_out)
{
    if (rc == want_rc && strcmp(mock_at_output(), want_out) == 0) { passed++; printf("PASS %s\n", name); }
    else { failed++; printf("FAIL %s (rc %d, out \"%s\")\n", name, rc, mock_at_output()); }
}

static void start(void) { mock_web_reset(); mock_net_reset(); mock_http_reset(); esp_at_ota_cmd_register(); }

static uint8_t ciupdate(const char *version, const char *part)
{
    g_web.para[0] = 0; g_web.para[1] = 0; g_web.para[2] = 0; g_web.para[3] = 1; g_web.npara = 4;
    mock_at_set_str(1, version);
    mock_at_set_str(2, part);
    return g_web.cmds[0].at_setupCmd(4);
}

#define Q(s) (const uint8_t *)(s), sizeof(s) - 1

int main(void)
{
    static uint8_t fw[600], ca[300];
    memset(fw, 0x5a, sizeof fw); fw[0] = 0xE9;
    memset(ca, 0x41, sizeof ca); ca[0] = 0xF1; ca[1] = 0xF1;
    const char *ok_out = "+CIPUPDATE:1\r\n+CIPUPDATE:2\r\n+CIPUPDATE:3\r\n+CIPUPDATE:4\r\n";
    const char *ver_list = "{\"rom_version\": \"v2.1.0\", \"size\": 600}";

    start();
    mock_http_queue(200, -1, Q("[{\"version\": \"v2.0.0\", \"x\": 1}, {\"version\": \"v1.9\", \"y\": 2}]"), 9);
    expect("cipfwver_lists_versions", g_web.cmds[1].at_queryCmd((uint8_t *)"+CIPFWVER"), ESP_AT_RESULT_CODE_OK,
           "+CIPFWVER:\"v2.0.0\"\r\n+CIPFWVER:\"v1.9\"\r\n");

    start();
    mock_http_queue(200, -1, Q("{\"rom_list\": []}"), 64);
    expect("cipfwver_no_versions", g_web.cmds[1].at_queryCmd((uint8_t *)"+CIPFWVER"), ESP_AT_RESULT_CODE_ERROR, "");

    start();
    mock_http_queue(200, -1, (const uint8_t *)ver_list, strlen(ver_list), 64);
    mock_http_queue(200, sizeof fw, fw, sizeof fw, 64);
    expect("ciupdate_firmware_ok", ciupdate("", "ota"), ESP_AT_RESULT_CODE_OK, ok_out);

    start();
    mock_http_queue(200, sizeof ca, ca, sizeof ca, 64);
    expect("ciupdate_partition_ok", ciupdate("v2.0.0", "client_ca"), ESP_AT_RESULT_CODE_OK, ok_out);

    start();
    fw[0] = 0x00;
    mock_http_queue(200, sizeof fw, fw, sizeof fw, 64);
    expect("ciupdate_bad_magic", ciupdate("v2.0.0", "ota"), ESP_AT_RESULT_CODE_OK,
           "+CIPUPDATE:1\r\n+CIPUPDATE:2\r\n+CIPUPDATE:3\r\n+CIPUPDATE:-1\r\n");
    fw[0] = 0xE9;

    start();
    mock_http_queue(404, 9, Q("not found"), 64);
    expect("ciupdate_http_404", ciupdate("v2.0.0", "ota"), ESP_AT_RESULT_CODE_OK, "+CIPUPDATE:1\r\n+CIPUPDATE:2\r\n+CIPUPDATE:-1\r\n");

    start();
    mock_http_queue(200, 9000, fw, sizeof fw, 64);
    expect("ciupdate_too_large", ciupdate("v2.0.0", "ota"), ESP_AT_RESULT_CODE_OK,
           "+CIPUPDATE:1\r\n+CIPUPDATE:2\r\n+CIPUPDATE:3\r\n+CIPUPDATE:-1\r\n");

    start();
    mock_http_queue(200, sizeof fw + 10, fw, sizeof fw, 64);
    expect("ciupdate_truncated", ciupdate("v2.0.0", "ota"), ESP_AT_RESULT_CODE_OK,
           "+CIPUPDATE:1\r\n+CIPUPDATE:2\r\n+CIPUPDATE:3\r\n+CIPUPDATE:-1\r\n");

    start();
    mock_http_queue(200, -1, Q("{\"rom_version\": \"vvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvv\", }"), 64);
    expect("ciupdate_version_too_long", ciupdate("", "ota"), ESP_AT_RESULT_CODE_OK,
           "+CIPUPDATE:1\r\n+CIPUPDATE:2\r\n+CIPUPDATE:-1\r\n");

    start();
    expect("ciupdate_unknown_partition", ciupdate("v2.0.0", "nope"), ESP_AT_RESULT_CODE_OK, "+CIPUPDATE:1\r\n+CIPUPDATE:-1\r\n");

    printf("RESULT passed=%d failed=%d\n", passed, failed);
    return failed ? 1 : 0;
}
