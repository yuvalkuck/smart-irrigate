// Host stub of esp_err.h. ESP_ERROR_CHECK throws ut::EspErrorCheck (ut_mocks.h) instead of abort().
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int esp_err_t;

#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NO_MEM 0x101
#define ESP_ERR_INVALID_ARG 0x102
#define ESP_ERR_INVALID_STATE 0x103
#define ESP_ERR_INVALID_SIZE 0x104
#define ESP_ERR_NOT_FOUND 0x105
#define ESP_ERR_NOT_SUPPORTED 0x106
#define ESP_ERR_TIMEOUT 0x107
#define ESP_ERR_INVALID_RESPONSE 0x108
#define ESP_ERR_INVALID_CRC 0x109

const char* esp_err_to_name(esp_err_t code);

// implemented in ut_mocks.cpp, throws ut::EspErrorCheck
void ut_esp_error_check_failed(esp_err_t rc, const char* file, int line, const char* expression);

#ifdef __cplusplus
}
#endif

#define ESP_ERROR_CHECK(x)                                                    \
    do {                                                                      \
        esp_err_t err_rc_ = (x);                                              \
        if (err_rc_ != ESP_OK) {                                              \
            ut_esp_error_check_failed(err_rc_, __FILE__, __LINE__, #x);       \
        }                                                                     \
    } while (0)
