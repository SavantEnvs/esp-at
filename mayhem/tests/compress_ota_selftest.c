/* Known-answer tests for the compressed-OTA download (at_compress_ota.c), built with normal flags
 * and run by mayhem/test.sh. Each case serves one HTTP body to at_compress_https_ota() and checks
 * the verdict and what landed in the OTA data partition. Prints "RESULT passed=<n> failed=<n>". */
#include <stdio.h>
#include <string.h>
#include <zlib.h>
#define OPENSSL_SUPPRESS_DEPRECATED
#include <openssl/md5.h>
#include "at_compress_ota.h"
#include "bootloader_custom_ota.h"
#include "mock_flash.h"

static int passed, failed;
static uint8_t img[MOCK_OTA_PART_SIZE + 512];

static size_t make_image(const char *body, uint32_t claimed_len, int break_crc, int break_md5)
{
    bootloader_custom_ota_header_t h;
    size_t bl = strlen(body);
    memset(&h, 0, sizeof h);
    memcpy(h.magic, "ESP", 4);
    h.version = 2;
    h.length = claimed_len;
    MD5((const unsigned char *)body, bl, h.md5);
    if (break_md5) h.md5[0] ^= 1;
    h.crc32 = (uint32_t)crc32(0, (const uint8_t *)&h, offsetof(bootloader_custom_ota_header_t, crc32));
    if (break_crc) h.crc32 ^= 1;
    memcpy(img, &h, sizeof h);
    memcpy(img + sizeof h, body, bl);
    return sizeof h + bl;
}

static void check(const char *name, size_t len, size_t chunk, esp_err_t want, int want_body_in_flash)
{
    esp_http_client_config_t cfg = { .url = "http://ota.example/fw.bin" };
    mock_http_serve(200, img, len, chunk);
    esp_err_t got = at_compress_https_ota(&cfg);
    int ok = (got == want);
    if (want_body_in_flash) ok = ok && memcmp(mock_ota_partition(), img, len) == 0;
    if (ok) { passed++; printf("PASS %s\n", name); }
    else { failed++; printf("FAIL %s (got %d want %d)\n", name, got, want); }
}

int main(void)
{
    const char *fw = "compressed firmware payload 0123456789";
    size_t n = make_image(fw, strlen(fw), 0, 0);
    check("valid_image", n, 4096, ESP_OK, 1);
    check("valid_image_split_reads", n, 100, ESP_OK, 1);
    n = make_image(fw, strlen(fw), 1, 0);
    check("bad_header_crc", n, 4096, ESP_FAIL, 0);
    n = make_image(fw, strlen(fw), 0, 1);
    check("bad_body_md5", n, 4096, ESP_FAIL, 0);
    n = make_image(fw, MOCK_OTA_PART_SIZE, 0, 0);
    check("length_exceeds_partition", n, 4096, ESP_FAIL, 0);
    n = make_image(fw, strlen(fw) + 10, 0, 0);
    check("truncated_body", n, 4096, ESP_FAIL, 0);
    n = make_image(fw, strlen(fw), 0, 0);
    img[0] = 'X';
    check("bad_magic", n, 4096, ESP_FAIL, 0);
    n = make_image(fw, strlen(fw), 0, 0);
    check("short_header_read", n, 20, ESP_FAIL, 0);
    printf("RESULT passed=%d failed=%d\n", passed, failed);
    return failed ? 1 : 0;
}
