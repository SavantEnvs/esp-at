#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#define OPENSSL_SUPPRESS_DEPRECATED
#include <openssl/md5.h>
#include "esp_partition.h"
#include "esp_rom_crc.h"
#include "esp_rom_md5.h"
#include "esp_http_client.h"
#include "mock_flash.h"

static uint8_t flash[MOCK_OTA_PART_SIZE];
static const esp_partition_t part = { .type = ESP_PARTITION_TYPE_DATA, .subtype = 0x22, .address = 0x200000,
                                      .size = MOCK_OTA_PART_SIZE, .label = "ota_data" };
static int http_status; static const uint8_t *http_body; static size_t http_len, http_pos, http_chunk;
static int client_obj;

const uint8_t *mock_ota_partition(void) { return flash; }
void mock_http_serve(int status, const uint8_t *body, size_t len, size_t chunk)
{
    http_status = status; http_body = body; http_len = len; http_pos = 0; http_chunk = chunk ? chunk : 1;
}

const esp_partition_t *esp_partition_find_first(esp_partition_type_t t, esp_partition_subtype_t s, const char *l)
{ (void)l; return (t == ESP_PARTITION_TYPE_DATA && s == 0x22) ? &part : NULL; }
/* Like IDF's esp_partition_*: reject accesses outside the partition. */
static int in_bounds(const esp_partition_t *p, size_t off, size_t size)
{ if (p != &part) abort(); return off <= p->size && size <= p->size - off; }
esp_err_t esp_partition_erase_range(const esp_partition_t *p, size_t off, size_t size)
{ if (!in_bounds(p, off, size)) return ESP_ERR_INVALID_ARG; memset(flash + off, 0xff, size); return ESP_OK; }
esp_err_t esp_partition_write(const esp_partition_t *p, size_t off, const void *src, size_t size)
{ if (!in_bounds(p, off, size)) return ESP_ERR_INVALID_ARG; memcpy(flash + off, src, size); return ESP_OK; }
esp_err_t esp_partition_read(const esp_partition_t *p, size_t off, void *dst, size_t size)
{ if (!in_bounds(p, off, size)) return ESP_ERR_INVALID_ARG; memcpy(dst, flash + off, size); return ESP_OK; }

uint32_t esp_rom_crc32_le(uint32_t crc, uint8_t const *buf, uint32_t len) { return (uint32_t)crc32(crc, buf, len); }
_Static_assert(sizeof(md5_context_t) >= sizeof(MD5_CTX), "md5 context");
void esp_rom_md5_init(md5_context_t *c) { MD5_Init((MD5_CTX *)c); }
void esp_rom_md5_update(md5_context_t *c, const void *b, uint32_t l) { MD5_Update((MD5_CTX *)c, b, l); }
void esp_rom_md5_final(uint8_t *d, md5_context_t *c) { MD5_Final(d, (MD5_CTX *)c); }

esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *c)
{ (void)c; return (esp_http_client_handle_t)&client_obj; }
esp_err_t esp_http_client_open(esp_http_client_handle_t h, int w) { (void)h; (void)w; return ESP_OK; }
int64_t esp_http_client_fetch_headers(esp_http_client_handle_t h) { (void)h; return (int64_t)http_len; }
int esp_http_client_get_status_code(esp_http_client_handle_t h) { (void)h; return http_status; }
/* Like IDF: up to len bytes of the body, 0 at its end. */
int esp_http_client_read(esp_http_client_handle_t h, char *buf, int len)
{
    (void)h;
    size_t left = http_len - http_pos, n = left < (size_t)len ? left : (size_t)len;
    if (n > http_chunk) n = http_chunk;
    memcpy(buf, http_body + http_pos, n);
    http_pos += n;
    return (int)n;
}
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t h) { (void)h; return ESP_OK; }
const char *esp_err_to_name(esp_err_t e) { (void)e; return "err"; }
