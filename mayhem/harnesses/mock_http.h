/* Host stand-in for ESP-IDF's HTTP client as the AT OTA commands (components/at/src/at_ota_cmd.c)
 * use it: each esp_http_client_init() takes the next queued server response (status, declared
 * Content-Length, body delivered in chunks). Also the AT-core string-parameter/output calls. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#define MOCK_HTTP_MAX_RESP 4
struct mock_http_resp { int status; int64_t content_length; const uint8_t *body; size_t len; size_t chunk; };
void mock_http_reset(void);
void mock_http_queue(int status, int64_t content_length, const uint8_t *body, size_t len, size_t chunk);
/* AT command string parameters (index -> value; NULL = omitted) */
void mock_at_set_str(int idx, const char *s);
/* Everything the command wrote to the AT port. */
const char *mock_at_output(void);
