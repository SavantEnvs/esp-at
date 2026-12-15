/* Host shim for the ESP ROM CRC routine; esp_rom_crc32_le(0, ...) is the standard (zlib) CRC-32. */
#pragma once
#include <stdint.h>
uint32_t esp_rom_crc32_le(uint32_t crc, uint8_t const *buf, uint32_t len);
