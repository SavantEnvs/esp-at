/* Fuzz the ESP-AT OTA commands (components/at/src/at_ota_cmd.c) against a malicious or spoofed OTA
 * server: the HTTP responses come from the input.
 *
 * The commands are reached through the table esp_at_ota_cmd_register() registers, as the AT core
 * would call them:
 *   cmd 0: AT+CIPFWVER?                          version list (body scanned for "version": ...)
 *   cmd 1: AT+CIUPDATE=0,"",<partition>,1        version query (rom_version scanner), then download
 *   cmd 2: AT+CIUPDATE=0,"v2.0.0",<partition>,1  download only
 * Firmware upgrades run non-blocking (the task runs inline) so success never reboots the device.
 *
 * Input: [cmd][partition] then up to 4 responses, each
 *   [flags][chunk][len_hi][len_lo][body ...]
 *   flags bit0: HTTP 404; bit1: no Content-Length (-1); bit2: Content-Length claims one byte more
 * Mocks are reset per input; at_ota_cmd.c's own state (s_ota_started, s_ota_status) returns to idle
 * at the end of every command. */
#include <stdint.h>
#include <stddef.h>
#include "esp_at.h"
#include "mock_http.h"
#include "mock_web.h"
#include "mock_net.h"

bool esp_at_ota_cmd_register(void);
static const char *const partitions[] = { "ota", "client_ca", "mqtt_key", "" };

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size < 2) return -1;
    mock_web_reset();
    mock_net_reset();
    mock_http_reset();
    esp_at_ota_cmd_register(); /* captured into g_web.cmds */
    size_t p = 0;
    int cmd = data[p++] % 3;
    const char *part = partitions[data[p++] % 4];
    for (int i = 0; i < MOCK_HTTP_MAX_RESP && size - p >= 4; i++) {
        uint8_t flags = data[p];
        size_t chunk = data[p + 1];
        size_t len = ((size_t)data[p + 2] << 8) | data[p + 3];
        p += 4;
        if (len > size - p) len = size - p;
        int64_t cl = (flags & 2) ? -1 : (int64_t)len + ((flags & 4) ? 1 : 0);
        mock_http_queue((flags & 1) ? 404 : 200, cl, data + p, len, chunk);
        p += len;
    }

    if (cmd == 0) {
        g_web.cmds[1].at_queryCmd((uint8_t *)"+CIPFWVER");
    } else {
        g_web.para[0] = 0; g_web.para[1] = 0; g_web.para[2] = 0; g_web.para[3] = 1; g_web.npara = 4;
        mock_at_set_str(1, cmd == 1 ? "" : "v2.0.0");
        mock_at_set_str(2, part);
        g_web.cmds[0].at_setupCmd(4);
    }
    return 0;
}
