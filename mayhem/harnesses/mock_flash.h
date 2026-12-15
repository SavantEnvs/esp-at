/* Host stand-ins for the compressed-OTA path (components/at/src/at_compress_ota.c): the data
 * partition it writes the image to (subtype 0x22, a bounds-checked RAM buffer), the ESP ROM CRC/MD5
 * routines, and an HTTP client whose response body is served from memory in chunks. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#define MOCK_OTA_PART_SIZE 16384
/* Serve status + body (read in pieces of at most chunk bytes) to the next HTTP download. */
void mock_http_serve(int status, const uint8_t *body, size_t len, size_t chunk);
/* The compressed-OTA partition's contents. */
const uint8_t *mock_ota_partition(void);
