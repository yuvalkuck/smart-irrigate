// Host stub of k0i05/esp_sht4x sht4x.h.
#pragma once
#include <stdint.h>
#include "esp_err.h"
#include "driver/i2c_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define I2C_SHT4X_DEV_ADDR_LO UINT8_C(0x44)
#define I2C_SHT4X_DEV_ADDR_HI UINT8_C(0x45)

typedef enum { SHT4X_HEATER_OFF = 0, SHT4X_HEATER_HIGH_LONG } sht4x_heater_modes_t;
typedef enum { SHT4X_REPEAT_HIGH = 0, SHT4X_REPEAT_MEDIUM, SHT4X_REPEAT_LOW } sht4x_repeat_modes_t;

typedef struct sht4x_config_s {
    uint16_t i2c_address;
    uint32_t i2c_clock_speed;
    sht4x_repeat_modes_t repeat_mode;
    sht4x_heater_modes_t heater_mode;
} sht4x_config_t;

typedef struct sht4x_context_t* sht4x_handle_t;

esp_err_t sht4x_init(const i2c_master_bus_handle_t master_handle, const sht4x_config_t* sht4x_config,
                     sht4x_handle_t* const sht4x_handle);
esp_err_t sht4x_get_measurement(sht4x_handle_t handle, float* const temperature, float* const humidity);

#ifdef __cplusplus
}
#endif
