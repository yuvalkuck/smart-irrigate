// Host stub of esp_sntp.h.
#pragma once
#include <stdint.h>
#include "sdkconfig.h"

#ifdef __cplusplus
extern "C" {
#endif

struct timeval;
typedef void (*esp_sntp_time_cb_t)(struct timeval* tv);

#define SNTP_MAX_SERVERS CONFIG_LWIP_SNTP_MAX_SERVERS

const char* esp_sntp_getservername(uint8_t idx);

#ifdef __cplusplus
}
#endif
