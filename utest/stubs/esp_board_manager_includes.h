// Host stub of the ESP Board Manager API. The default fakes look the name up in ut::board (ut_mocks.h).
#pragma once
#include "esp_err.h"
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    gpio_num_t gpio_num;
} periph_gpio_handle_t;

typedef union {
    void* continuous;
    adc_oneshot_unit_handle_t oneshot;
} periph_adc_handle_t;

typedef struct {
    adc_channel_t channel_id;
    adc_oneshot_unit_init_cfg_t unit_cfg;
    adc_oneshot_chan_cfg_t chan_cfg;
} periph_adc_oneshot_cfg_t;

typedef struct {
    int role;
    union {
        periph_adc_oneshot_cfg_t oneshot;
    } cfg;
} periph_adc_config_t;

esp_err_t esp_board_manager_init(void);
esp_err_t esp_board_manager_get_periph_handle(const char* periph_name, void** periph_handle);
esp_err_t esp_board_manager_get_periph_config(const char* periph_name, void** config);

#ifdef __cplusplus
}
#endif
