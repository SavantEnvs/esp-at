/* Host shim for the FreeRTOS APIs the AT sources use; implemented by the harness mocks
 * (mayhem/harnesses/mock_net.c, mock_web.c). */
#pragma once
#include <stdint.h>
typedef void *EventGroupHandle_t; typedef uint32_t EventBits_t;
typedef void *TimerHandle_t;
typedef void *TaskHandle_t;
typedef uint32_t TickType_t;
typedef void (*TimerCallbackFunction_t)(TimerHandle_t);
#define pdTRUE 1
#define pdFALSE 0
#define portMAX_DELAY 0xffffffff
#define portTICK_PERIOD_MS 1
EventGroupHandle_t xEventGroupCreate(void);
EventBits_t xEventGroupSetBits(EventGroupHandle_t, EventBits_t);
EventBits_t xEventGroupWaitBits(EventGroupHandle_t, EventBits_t, int, int, uint32_t);
void vEventGroupDelete(EventGroupHandle_t);
int xTaskCreate(void (*fn)(void *), const char *, int, void *, int, void *);
void vTaskDelete(void *);
void vTaskDelay(TickType_t);
TimerHandle_t xTimerCreate(const char *, TickType_t, int, void *, TimerCallbackFunction_t);
int xTimerStart(TimerHandle_t, TickType_t);
int xTimerStop(TimerHandle_t, TickType_t);
int xTimerDelete(TimerHandle_t, TickType_t);
TickType_t xTaskGetTickCount(void);
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
#define pdTICKS_TO_MS(t) ((uint32_t)(t))
