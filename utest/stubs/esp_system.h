// Host stub of esp_system.h.
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void esp_restart(void);
uint32_t esp_get_free_heap_size(void);
const char* esp_get_idf_version(void);

#ifdef __cplusplus
}
#endif
