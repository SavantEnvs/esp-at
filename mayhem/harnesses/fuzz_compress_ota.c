/* Fuzz the ESP-AT compressed-OTA download (components/at/src/at_compress_ota.c, the legacy
 * esp-bootloader-plus v2 format used by AT+CIUPDATE/AT+USEROTA on compressed-image modules).
 * The input is the OTA server's HTTP response: [chunk][body...]. It enters through the public
 * at_compress_https_ota(), which streams the body into the OTA data partition through
 * at_compress_ota_write() (header magic/version/length/CRC checks, bounded partition writes) and
 * verifies it in at_compress_ota_end() (header re-check, MD5 of the body read back from flash).
 * `chunk` is how many bytes each esp_http_client_read() returns, as a network would split them.
 * Every call erases the partition first, so no state carries between inputs. */
#include <stddef.h>
#include <stdint.h>
#include "at_compress_ota.h"
#include "mock_flash.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size < 1) return -1;
    size_t chunk = (size_t)data[0] * 64 + 1;
    mock_http_serve(200, data + 1, size - 1, chunk);
    esp_http_client_config_t config = { .url = "http://ota.example/firmware.bin" };
    at_compress_https_ota(&config);
    return 0;
}
