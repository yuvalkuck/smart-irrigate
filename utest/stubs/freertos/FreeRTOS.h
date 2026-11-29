// Host stub of FreeRTOS (task + event group API in one header).
// Time is the mock clock ut::ticks: vTaskDelay advances it, xTaskGetTickCount reads it.
// In ESP-IDF esp_system.h and esp_rom_sys.h come in through FreeRTOS.h, so they do here too.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "sdkconfig.h"
#include "esp_rom_sys.h"
#include "esp_system.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef uint32_t TickType_t;
typedef int BaseType_t;
typedef unsigned int UBaseType_t;
typedef uint32_t EventBits_t;
typedef void* TaskHandle_t;
typedef void* EventGroupHandle_t;
typedef void (*TaskFunction_t)(void*);

#define pdFALSE 0
#define pdTRUE 1
#define pdFAIL 0
#define pdPASS 1
#define portMAX_DELAY ((TickType_t)0xffffffffUL)
#define configTICK_RATE_HZ CONFIG_FREERTOS_HZ
#define portTICK_PERIOD_MS ((TickType_t)1000 / configTICK_RATE_HZ)
#define pdMS_TO_TICKS(xTimeInMs) ((TickType_t)(((uint64_t)(xTimeInMs) * (uint64_t)configTICK_RATE_HZ) / 1000U))
#define tskIDLE_PRIORITY ((UBaseType_t)0U)

#ifndef BIT0
#define BIT0 0x00000001
#define BIT1 0x00000002
#define BIT2 0x00000004
#define BIT3 0x00000008
#endif

// implemented in ut_mocks.cpp, throws ut::AssertFailed
void ut_config_assert_failed(const char* file, int line, const char* expression);
#define configASSERT(x)                                         \
    do {                                                        \
        if (!(x)) ut_config_assert_failed(__FILE__, __LINE__, #x); \
    } while (0)

void vTaskDelay(TickType_t ticks);
TickType_t xTaskGetTickCount(void);
BaseType_t xTaskCreate(TaskFunction_t task, const char* name, uint32_t stack, void* param, UBaseType_t priority,
                       TaskHandle_t* handle);

EventGroupHandle_t xEventGroupCreate(void);
EventBits_t xEventGroupSetBits(EventGroupHandle_t group, EventBits_t bits);
EventBits_t xEventGroupWaitBits(EventGroupHandle_t group, EventBits_t bits, BaseType_t clear, BaseType_t all,
                                TickType_t wait);

#ifdef __cplusplus
}
#endif
