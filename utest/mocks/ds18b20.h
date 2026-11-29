// Host stub of espressif/ds18b20 ds18b20.h.
#pragma once
#include "esp_err.h"
#include "onewire_bus.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ds18b20_device_t* ds18b20_device_handle_t;

typedef enum {
    DS18B20_RESOLUTION_9B,
    DS18B20_RESOLUTION_10B,
    DS18B20_RESOLUTION_11B,
    DS18B20_RESOLUTION_12B,
} ds18b20_resolution_t;

typedef struct {
    int reserved;
} ds18b20_config_t;

esp_err_t ds18b20_new_device_from_bus(onewire_bus_handle_t bus, const ds18b20_config_t* config,
                                      ds18b20_device_handle_t* ret_ds18b20);
esp_err_t ds18b20_set_resolution(ds18b20_device_handle_t ds18b20, ds18b20_resolution_t resolution);
esp_err_t ds18b20_trigger_temperature_conversion(ds18b20_device_handle_t ds18b20);
esp_err_t ds18b20_get_temperature(ds18b20_device_handle_t ds18b20, float* temperature);

#ifdef __cplusplus
}
#endif
