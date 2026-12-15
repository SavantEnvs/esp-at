#include <stdlib.h>
#include <string.h>
#include "esp_at.h"
#include "esp_http_client.h"
#include "freertos/FreeRTOS.h"
#include "at_ota.h"
#include "mock_http.h"

static struct mock_http_resp resp[MOCK_HTTP_MAX_RESP];
static int nresp, next_resp;
struct esp_http_client { struct mock_http_resp *r; size_t pos; esp_http_client_config_t cfg; };
static const char *str_para[8];
static char out[1024]; static size_t out_len;
static TickType_t ticks;

void mock_http_reset(void)
{
    memset(resp, 0, sizeof resp); nresp = next_resp = 0;
    memset(str_para, 0, sizeof str_para);
    out_len = 0; out[0] = 0; ticks = 0;
}
void mock_http_queue(int status, int64_t cl, const uint8_t *body, size_t len, size_t chunk)
{
    if (nresp >= MOCK_HTTP_MAX_RESP) return;
    resp[nresp++] = (struct mock_http_resp){ status, cl, body, len, chunk ? chunk : 1 };
}
void mock_at_set_str(int idx, const char *s) { if (idx >= 0 && idx < 8) str_para[idx] = s; }
const char *mock_at_output(void) { return out; }

/* ---- HTTP client ---- */
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *config)
{
    if (next_resp >= nresp) return NULL; /* server unreachable */
    struct esp_http_client *c = calloc(1, sizeof *c);
    c->r = &resp[next_resp++]; c->cfg = *config;
    return c;
}
esp_err_t esp_http_client_open(esp_http_client_handle_t c, int w)
{
    (void)w;
    if (c->cfg.event_handler) {
        esp_http_client_event_t e = { .event_id = HTTP_EVENT_ON_CONNECTED, .client = c, .user_data = c->cfg.user_data };
        c->cfg.event_handler(&e);
    }
    return ESP_OK;
}
/* Like IDF: 0 for a chunked body (no Content-Length), else the Content-Length. */
int64_t esp_http_client_fetch_headers(esp_http_client_handle_t c) { return c->r->content_length < 0 ? 0 : c->r->content_length; }
int esp_http_client_get_status_code(esp_http_client_handle_t c) { return c->r->status; }
int64_t esp_http_client_get_content_length(esp_http_client_handle_t c) { return c->r->content_length; }
bool esp_http_client_is_complete_data_received(esp_http_client_handle_t c) { return c->pos >= c->r->len; }
/* Like IDF: fills up to len bytes unless the body ends first (a short read means the body is done
 * or the connection stalled); 0 once the body is done. */
int esp_http_client_read(esp_http_client_handle_t c, char *buf, int len)
{
    size_t left = c->r->len - c->pos, n = left < (size_t)len ? left : (size_t)len;
    memcpy(buf, c->r->body + c->pos, n);
    c->pos += n;
    return (int)n;
}
/* Like IDF: the body is handed to the event handler as HTTP_EVENT_ON_DATA pieces. */
esp_err_t esp_http_client_perform(esp_http_client_handle_t c)
{
    esp_http_client_open(c, 0);
    while (c->pos < c->r->len) {
        size_t n = c->r->len - c->pos; if (n > c->r->chunk) n = c->r->chunk;
        esp_http_client_event_t e = { .event_id = HTTP_EVENT_ON_DATA, .client = c, .data = (void *)(c->r->body + c->pos),
                                      .data_len = (int)n, .user_data = c->cfg.user_data };
        c->pos += n;
        if (c->cfg.event_handler) c->cfg.event_handler(&e);
    }
    return ESP_OK;
}
esp_err_t esp_http_client_set_header(esp_http_client_handle_t c, const char *k, const char *v) { (void)c; (void)k; (void)v; return ESP_OK; }
esp_err_t esp_http_client_set_timeout_ms(esp_http_client_handle_t c, int t) { (void)c; (void)t; return ESP_OK; }
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t c) { free(c); return ESP_OK; }

/* ---- AT core ---- */
esp_at_para_parse_ret_t esp_at_get_para_as_str(int32_t i, uint8_t **r)
{
    if (i < 0 || i >= 8 || str_para[i] == NULL) return ESP_AT_PARA_PARSE_RESULT_OMITTED;
    *r = (uint8_t *)str_para[i];
    return ESP_AT_PARA_PARSE_RESULT_OK;
}
int32_t esp_at_port_write_data(uint8_t *d, int32_t len)
{
    for (int32_t i = 0; i < len && out_len + 1 < sizeof out; i++) out[out_len++] = (char)d[i];
    out[out_len] = 0;
    return len;
}
void esp_at_write_result(uint8_t code) { (void)code; }
bool esp_at_port_wait_write_complete(int32_t t) { (void)t; return true; }
void esp_at_restart(void) { abort(); } /* the harness only runs firmware upgrades in non-blocking mode, which never restarts */
uint32_t esp_at_get_module_id(void) { return 1; }
const char *esp_at_get_ota_token_by_id(uint32_t id, at_ota_mode_t mode) { (void)id; return mode == AT_OTA_OVER_HTTP ? "0123456789abcdef0123456789abcdef01234567" : NULL; }
void esp_at_http_handle_error_event(esp_http_client_event_t *e) { (void)e; }
const uint8_t *esp_at_get_current_cmd_name(void) { return (const uint8_t *)"+CIPFWVER"; }
esp_err_t esp_at_ota_load_ca(int id, char **pem) { (void)id; *pem = NULL; return ESP_FAIL; }
esp_err_t esp_at_ota_check_time(void) { return ESP_FAIL; }
TickType_t xTaskGetTickCount(void) { return ticks += 10; }
