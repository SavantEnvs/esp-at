/* Host stand-ins for what the ESP-AT web config server (components/at/src/at_web_server_cmd.c) runs
 * on: ESP-IDF's HTTP server, Wi-Fi driver, OTA/partition flash and FreeRTOS timers, plus the few
 * closed-source AT-core calls it makes. The HTTP side is driven by the harness: it picks a
 * registered route and serves the request body/headers from the fuzz input. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "esp_http_server.h"
#include "esp_wifi.h"
#include "esp_at.h"

#define MOCK_MAX_ROUTES 16
#define MOCK_MAX_APS 16

struct mock_web {
    /* filled by the server under test */
    const esp_at_cmd_t *cmds; uint32_t ncmds;
    httpd_uri_t routes[MOCK_MAX_ROUTES]; int nroutes;
    httpd_err_handler_func_t err_handler;
    TimerCallbackFunction_t timer_cb; bool timer_live;
    /* environment, set per input by the harness */
    int32_t para[4]; int npara;
    wifi_mode_t mode;
    wifi_ap_record_t aps[MOCK_MAX_APS]; uint16_t naps;
    /* current request */
    const uint8_t *body; size_t body_len, body_pos; size_t chunk;
    const char *hdr; size_t hdr_len; bool has_hdr;
    /* responses */
    char resp[2048]; size_t resp_len;
    char mcu[256]; size_t mcu_len;
};
extern struct mock_web g_web;

/* Partitions: an OTA slot and an AT customised partition "client_ca", 8 KiB each. */
void mock_web_reset(void);
/* Serve one request to route index r declaring content_len; the peer sends the len bytes of body
 * (fewer than content_len = it closed early). Returns the handler's result. */
esp_err_t mock_web_request(int r, size_t content_len, const uint8_t *body, size_t len, size_t chunk, const char *hdr, size_t hdr_len, bool has_hdr);
