// Host stub of esp_log.h. Every log line is recorded in ut::logs (ut_mocks.h).
#pragma once
#include <inttypes.h>
#include <stdio.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

void ut_log(char level, const char* tag, const char* format, ...);

#ifdef __cplusplus
}
#endif

#define ESP_LOGE(tag, format, ...) ut_log('E', tag, format, ##__VA_ARGS__)
#define ESP_LOGW(tag, format, ...) ut_log('W', tag, format, ##__VA_ARGS__)
#define ESP_LOGI(tag, format, ...) ut_log('I', tag, format, ##__VA_ARGS__)
#define ESP_LOGD(tag, format, ...) ut_log('D', tag, format, ##__VA_ARGS__)
#define ESP_LOGV(tag, format, ...) ut_log('V', tag, format, ##__VA_ARGS__)
