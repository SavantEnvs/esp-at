#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mock_web.h"
#include "esp_ota_ops.h"
#include "esp_timer.h"
#include "esp_partition.h"

struct mock_web g_web;

#define PART_SIZE 8192
static uint8_t ota_flash[PART_SIZE], ca_flash[PART_SIZE];
static const esp_partition_t part_running = { .type = ESP_PARTITION_TYPE_APP, .address = 0x10000, .size = PART_SIZE, .label = "ota_0" };
static const esp_partition_t part_ota = { .type = ESP_PARTITION_TYPE_APP, .address = 0x110000, .size = PART_SIZE, .label = "ota_1" };
static const esp_partition_t part_ca = { .type = ESP_PARTITION_TYPE_DATA, .address = 0x210000, .size = PART_SIZE, .label = "client_ca" };
static int64_t now_us;
static int ota_open; static size_t ota_written;

static uint8_t *flash_of(const esp_partition_t *p)
{
    if (p == &part_ota) return ota_flash;
    if (p == &part_ca) return ca_flash;
    abort(); /* the server may only write partitions it was handed */
}

void mock_web_reset(void)
{
    const esp_at_cmd_t *cmds = g_web.cmds; uint32_t n = g_web.ncmds;
    memset(&g_web, 0, sizeof g_web);
    g_web.cmds = cmds; g_web.ncmds = n;
    memset(ota_flash, 0xff, sizeof ota_flash); memset(ca_flash, 0xff, sizeof ca_flash);
    now_us = 0; ota_open = 0; ota_written = 0;
}

esp_err_t mock_web_request(int r, size_t content_len, const uint8_t *body, size_t len, size_t chunk, const char *hdr, size_t hdr_len, bool has_hdr)
{
    if (r < 0 || r >= g_web.nroutes) return ESP_FAIL;
    httpd_req_t *req = calloc(1, sizeof *req);
    req->method = g_web.routes[r].method;
    req->content_len = content_len;
    req->user_ctx = g_web.routes[r].user_ctx;
    g_web.body = body; g_web.body_len = len; g_web.body_pos = 0; g_web.chunk = chunk ? chunk : 1;
    g_web.hdr = hdr; g_web.hdr_len = hdr_len; g_web.has_hdr = has_hdr;
    g_web.resp_len = 0; g_web.resp[0] = 0;
    esp_err_t ret = g_web.routes[r].handler(req);
    free(req);
    return ret;
}

/* ---- AT core ---- */
bool esp_at_custom_cmd_array_register(const esp_at_cmd_t *a, uint32_t n) { g_web.cmds = a; g_web.ncmds = n; return true; }
esp_at_para_parse_ret_t esp_at_get_para_as_digit(int32_t i, int32_t *v)
{
    if (i < 0 || i >= g_web.npara) return ESP_AT_PARA_PARSE_RESULT_FAIL;
    *v = g_web.para[i];
    return ESP_AT_PARA_PARSE_RESULT_OK;
}
int32_t esp_at_port_active_write_data(uint8_t *d, int32_t len)
{
    for (int32_t i = 0; i < len && g_web.mcu_len + 1 < sizeof g_web.mcu; i++) g_web.mcu[g_web.mcu_len++] = (char)d[i];
    g_web.mcu[g_web.mcu_len] = 0;
    return len;
}
uint32_t esp_at_get_version(void) { return 0x04010000; }
const esp_partition_t *esp_at_custom_partition_find(esp_partition_type_t t, esp_partition_subtype_t s, const char *label)
{ (void)t; (void)s; return (label && strcmp(label, part_ca.label) == 0) ? &part_ca : NULL; }
const esp_partition_t *esp_at_custom_partition_find_next(const esp_partition_t *start)
{ return start == NULL ? &part_ca : NULL; }
void esp_at_wifi_disconnect(void) {}
void esp_at_wifi_reconnect_stop(void) {}
void esp_at_wifi_reconnect_init(bool f) { (void)f; }
void esp_at_wifi_connect(void) {}
esp_err_t esp_at_wifi_scan_start(const wifi_scan_config_t *c, bool b) { (void)c; (void)b; return ESP_OK; }
esp_err_t esp_event_handler_instance_register(esp_event_base_t b, int32_t id, void (*h)(void *, esp_event_base_t, int32_t, void *), void *a, void *i)
{ (void)b; (void)id; (void)h; (void)a; (void)i; return ESP_OK; }
const char *esp_err_to_name(esp_err_t e) { (void)e; return "err"; }

/* ---- Wi-Fi: scan results come from the input (SSIDs are whatever nearby APs broadcast) ---- */
esp_err_t esp_wifi_get_mode(wifi_mode_t *m) { *m = g_web.mode; return ESP_OK; }
esp_err_t esp_wifi_set_config(wifi_interface_t i, wifi_config_t *c) { (void)i; (void)c; return ESP_OK; }
esp_err_t esp_wifi_ap_get_sta_list(wifi_sta_list_t *s)
{
    memset(s, 0, sizeof *s);
    s->num = 1;
    memcpy(s->sta[0].mac, "\x02\x11\x22\x33\x44\x55", 6);
    return ESP_OK;
}
esp_err_t esp_wifi_scan_get_ap_records(uint16_t *number, wifi_ap_record_t *recs)
{
    uint16_t n = g_web.naps < *number ? g_web.naps : *number;
    memcpy(recs, g_web.aps, n * sizeof *recs);
    *number = n;
    return ESP_OK;
}
esp_err_t esp_wifi_scan_get_ap_num(uint16_t *n) { *n = g_web.naps; return ESP_OK; }
esp_err_t esp_wifi_scan_stop(void) { return ESP_OK; }
esp_err_t esp_wifi_get_mac(wifi_interface_t i, uint8_t mac[6]) { (void)i; memcpy(mac, "\x02\x11\x22\x33\x44\x56", 6); return ESP_OK; }
int64_t esp_timer_get_time(void) { now_us += 1000000; return now_us; } /* one second per look at the clock */

/* ---- FreeRTOS timers: one live timer, fired by the harness ---- */
static int timer_obj;
TimerHandle_t xTimerCreate(const char *n, TickType_t p, int r, void *id, TimerCallbackFunction_t cb)
{ (void)n; (void)p; (void)r; (void)id; g_web.timer_cb = cb; g_web.timer_live = true; return &timer_obj; }
int xTimerStart(TimerHandle_t t, TickType_t w) { (void)t; (void)w; return 1; }
int xTimerStop(TimerHandle_t t, TickType_t w) { (void)t; (void)w; return 1; }
int xTimerDelete(TimerHandle_t t, TickType_t w) { (void)t; (void)w; g_web.timer_live = false; return 1; }
void vEventGroupDelete(EventGroupHandle_t h) { (void)h; }
void vTaskDelay(TickType_t t) { (void)t; }

/* ---- OTA + partitions: bounds-checked RAM flash ---- */
const esp_partition_t *esp_ota_get_boot_partition(void) { return &part_running; }
const esp_partition_t *esp_ota_get_running_partition(void) { return &part_running; }
const esp_partition_t *esp_ota_get_next_update_partition(const esp_partition_t *s) { (void)s; return &part_ota; }
const esp_partition_t *esp_partition_find_first(esp_partition_type_t t, esp_partition_subtype_t s, const char *l) { (void)t; (void)s; (void)l; return NULL; }
esp_err_t esp_ota_begin(const esp_partition_t *p, size_t sz, esp_ota_handle_t *h)
{
    if (p != &part_ota || ota_open) return ESP_ERR_INVALID_ARG;
    (void)sz; ota_open = 1; ota_written = 0; memset(ota_flash, 0xff, sizeof ota_flash); *h = 1; return ESP_OK;
}
esp_err_t esp_ota_write(esp_ota_handle_t h, const void *d, size_t sz)
{
    if (h != 1 || !ota_open) return ESP_ERR_INVALID_ARG;
    if (sz > PART_SIZE - ota_written) return ESP_ERR_INVALID_ARG; /* IDF rejects writes past the slot */
    memcpy(ota_flash + ota_written, d, sz); ota_written += sz; return ESP_OK;
}
/* Like IDF, an image must start with the ESP image magic byte 0xE9 to validate. */
esp_err_t esp_ota_end(esp_ota_handle_t h)
{
    if (h != 1 || !ota_open) return ESP_ERR_INVALID_ARG;
    ota_open = 0;
    return (ota_written > 0 && ota_flash[0] == 0xE9) ? ESP_OK : ESP_ERR_OTA_VALIDATE_FAILED;
}
esp_err_t esp_ota_abort(esp_ota_handle_t h) { (void)h; ota_open = 0; return ESP_OK; }
esp_err_t esp_ota_set_boot_partition(const esp_partition_t *p) { return p == &part_ota ? ESP_OK : ESP_FAIL; }
esp_err_t esp_partition_erase_range(const esp_partition_t *p, size_t off, size_t size)
{
    uint8_t *f = flash_of(p);
    if (off > p->size || size > p->size - off) return ESP_ERR_INVALID_ARG;
    memset(f + off, 0xff, size); return ESP_OK;
}
esp_err_t esp_partition_write(const esp_partition_t *p, size_t off, const void *src, size_t size)
{
    uint8_t *f = flash_of(p);
    if (off > p->size || size > p->size - off) return ESP_ERR_INVALID_ARG; /* as IDF */
    memcpy(f + off, src, size); return ESP_OK;
}
esp_err_t esp_partition_read(const esp_partition_t *p, size_t off, void *dst, size_t size)
{
    uint8_t *f = flash_of(p);
    if (off > p->size || size > p->size - off) return ESP_ERR_INVALID_ARG;
    memcpy(dst, f + off, size); return ESP_OK;
}

/* ---- HTTP server ---- */
static int server_obj;
esp_err_t httpd_start(httpd_handle_t *h, const httpd_config_t *c) { (void)c; *h = &server_obj; g_web.nroutes = 0; return ESP_OK; }
esp_err_t httpd_stop(httpd_handle_t h) { (void)h; g_web.nroutes = 0; return ESP_OK; }
esp_err_t httpd_register_uri_handler(httpd_handle_t h, const httpd_uri_t *u)
{ (void)h; if (g_web.nroutes >= MOCK_MAX_ROUTES) return ESP_FAIL; g_web.routes[g_web.nroutes++] = *u; return ESP_OK; }
esp_err_t httpd_register_err_handler(httpd_handle_t h, httpd_err_code_t e, httpd_err_handler_func_t f) { (void)h; (void)e; g_web.err_handler = f; return ESP_OK; }
/* Like IDF's httpd_req_recv: at most buf_len bytes of the remaining body, in network-sized chunks. */
int httpd_req_recv(httpd_req_t *r, char *buf, size_t buf_len)
{
    (void)r;
    size_t left = g_web.body_len - g_web.body_pos;
    if (left == 0) return HTTPD_SOCK_ERR_FAIL; /* peer closed before content_len bytes */
    size_t n = left < buf_len ? left : buf_len;
    if (n > g_web.chunk) n = g_web.chunk;
    memcpy(buf, g_web.body + g_web.body_pos, n);
    g_web.body_pos += n;
    return (int)n;
}
size_t httpd_req_get_hdr_value_len(httpd_req_t *r, const char *f)
{ (void)r; return (g_web.has_hdr && strcmp(f, "Object") == 0) ? g_web.hdr_len : 0; }
/* Like IDF: copies a truncated, NUL-terminated value; ESP_ERR_NOT_FOUND without the header. */
esp_err_t httpd_req_get_hdr_value_str(httpd_req_t *r, const char *f, char *val, size_t val_size)
{
    (void)r;
    if (!g_web.has_hdr || strcmp(f, "Object") != 0) return ESP_ERR_NOT_FOUND;
    if (val_size == 0) return ESP_ERR_INVALID_ARG;
    size_t n = g_web.hdr_len < val_size - 1 ? g_web.hdr_len : val_size - 1;
    memcpy(val, g_web.hdr, n); val[n] = 0;
    return g_web.hdr_len < val_size ? ESP_OK : 0x10b; /* ESP_ERR_HTTPD_RESULT_TRUNC */
}
esp_err_t httpd_resp_send(httpd_req_t *r, const char *buf, ssize_t len)
{
    (void)r;
    if (len == HTTPD_RESP_USE_STRLEN) len = buf ? (ssize_t)strlen(buf) : 0;
    size_t n = (size_t)len < sizeof g_web.resp - 1 ? (size_t)len : sizeof g_web.resp - 1;
    if (n) memcpy(g_web.resp, buf, n);
    g_web.resp[n] = 0; g_web.resp_len = (size_t)len;
    return ESP_OK;
}
esp_err_t httpd_resp_send_chunk(httpd_req_t *r, const char *buf, ssize_t len)
{ if (buf == NULL) return ESP_OK; return httpd_resp_send(r, buf, len); }
esp_err_t httpd_resp_set_type(httpd_req_t *r, const char *t) { (void)r; (void)t; return ESP_OK; }
esp_err_t httpd_resp_set_status(httpd_req_t *r, const char *s) { (void)r; (void)s; return ESP_OK; }
esp_err_t httpd_resp_set_hdr(httpd_req_t *r, const char *f, const char *v) { (void)r; (void)f; (void)v; return ESP_OK; }
esp_err_t httpd_resp_send_err(httpd_req_t *r, httpd_err_code_t e, const char *m) { (void)e; return httpd_resp_send(r, m, HTTPD_RESP_USE_STRLEN); }
esp_err_t httpd_resp_send_500(httpd_req_t *r) { return httpd_resp_send(r, "500", 3); }

/* index.html is linked into the firmware as a binary blob (_binary_index_html_start/_end); the host
 * build links a stub page under the same symbols. */
__asm__(".section .rodata\n"
        ".globl _binary_index_html_start\n.globl _binary_index_html_end\n"
        "_binary_index_html_start: .ascii \"<html></html>\"\n"
        "_binary_index_html_end:\n.previous\n");
