/* Host shim standing in for components/at/include/esp_at.h + esp_at_core.h, whose declarations
 * belong to the closed-source AT core (libesp32*_at_core.a) and pull in most of ESP-IDF. Only the
 * core APIs the compiled sources call are declared; mayhem/harnesses/mock_web.c implements them. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"
#include "esp_partition.h"
#include "esp_wifi.h"
typedef enum { ESP_AT_PARA_PARSE_RESULT_FAIL = -1, ESP_AT_PARA_PARSE_RESULT_OK = 0, ESP_AT_PARA_PARSE_RESULT_OMITTED } esp_at_para_parse_ret_t;
typedef enum { ESP_AT_RESULT_CODE_OK = 0, ESP_AT_RESULT_CODE_ERROR = 1, ESP_AT_RESULT_CODE_FAIL = 2 } esp_at_result_code_string_index;
typedef struct {
    char *at_cmdName;
    uint8_t (*at_testCmd)(uint8_t *cmd_name);
    uint8_t (*at_queryCmd)(uint8_t *cmd_name);
    uint8_t (*at_setupCmd)(uint8_t para_num);
    uint8_t (*at_exeCmd)(uint8_t *cmd_name);
} esp_at_cmd_struct;
typedef esp_at_cmd_struct esp_at_cmd_t;
bool esp_at_custom_cmd_array_register(const esp_at_cmd_t *custom_at_cmd_array, uint32_t cmd_num);
esp_at_para_parse_ret_t esp_at_get_para_as_digit(int32_t para_index, int32_t *value);
int32_t esp_at_port_active_write_data(uint8_t *data, int32_t len);
uint32_t esp_at_get_version(void);
const esp_partition_t *esp_at_custom_partition_find(esp_partition_type_t type, esp_partition_subtype_t subtype, const char *label);
void esp_at_wifi_disconnect(void);
void esp_at_wifi_reconnect_stop(void);
void esp_at_wifi_reconnect_init(bool force);
void esp_at_wifi_connect(void);
esp_err_t esp_at_wifi_scan_start(const wifi_scan_config_t *config, bool block);
/* esp_event: the IP-event registration is a no-op on the host. */
typedef const char *esp_event_base_t;
#define IP_EVENT "IP_EVENT"
#define IP_EVENT_STA_GOT_IP 0
esp_err_t esp_event_handler_instance_register(esp_event_base_t, int32_t, void (*)(void *, esp_event_base_t, int32_t, void *), void *, void *);
/* Register functions run from the core's init section on the chip; the harness calls them directly. */
#define ESP_AT_CMD_SET_FIRST_INIT_FN(f, p) bool (f)(void)
#ifndef CONFIG_APP_PROJECT_VER
#define CONFIG_APP_PROJECT_VER "v5.0.0.0-host"
#endif
#ifndef CONFIG_AT_WEB_ROOT_DIR
#define CONFIG_AT_WEB_ROOT_DIR "/"
#endif
/* used by the OTA commands (at_ota_cmd.c) */
#include "esp_http_client.h"
#define ESP_AT_BUF_ON_STACK_SIZE 128
#define ESP_AT_PORT_TX_WAIT_MS_MAX 30000
#define ESP_AT_LOGE(tag, ...) ((void)0)
#define ESP_AT_LOGI(tag, ...) ((void)0)
#define ESP_AT_LOGW(tag, ...) ((void)0)
#define pdPASS 1
esp_at_para_parse_ret_t esp_at_get_para_as_str(int32_t para_index, uint8_t **result);
int32_t esp_at_port_write_data(uint8_t *data, int32_t len);
void esp_at_write_result(uint8_t result_code);
bool esp_at_port_wait_write_complete(int32_t timeout_msec);
void esp_at_restart(void);
uint32_t esp_at_get_module_id(void);
void esp_at_http_handle_error_event(esp_http_client_event_t *evt);
const uint8_t *esp_at_get_current_cmd_name(void);
#ifndef CONFIG_AT_OTA_SERVER_IP
#define CONFIG_AT_OTA_SERVER_IP "192.168.4.10"
#define CONFIG_AT_OTA_SERVER_PORT 80
#endif
