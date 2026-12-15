/* Host shim for esp_partition.h: partitions are RAM buffers owned by mock_web.c. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "esp_err.h"
typedef enum { ESP_PARTITION_TYPE_APP = 0, ESP_PARTITION_TYPE_DATA = 1 } esp_partition_type_t;
typedef int esp_partition_subtype_t;
typedef struct {
    void *flash_chip;
    esp_partition_type_t type;
    esp_partition_subtype_t subtype;
    uint32_t address;
    uint32_t size;
    uint32_t erase_size;
    char label[17];
    bool encrypted;
    bool readonly;
} esp_partition_t;
esp_err_t esp_partition_erase_range(const esp_partition_t *p, size_t off, size_t size);
esp_err_t esp_partition_write(const esp_partition_t *p, size_t dst_off, const void *src, size_t size);
esp_err_t esp_partition_read(const esp_partition_t *p, size_t src_off, void *dst, size_t size);
const esp_partition_t *esp_partition_find_first(esp_partition_type_t type, esp_partition_subtype_t subtype, const char *label);
