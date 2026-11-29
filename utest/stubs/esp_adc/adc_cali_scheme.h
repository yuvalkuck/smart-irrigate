// Host stub of esp_adc/adc_cali_scheme.h (curve fitting scheme of the ESP32-C6).
#pragma once
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_oneshot.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    adc_unit_t unit_id;
    adc_channel_t chan;
    adc_atten_t atten;
    adc_bitwidth_t bitwidth;
} adc_cali_curve_fitting_config_t;

esp_err_t adc_cali_create_scheme_curve_fitting(const adc_cali_curve_fitting_config_t* config,
                                               adc_cali_handle_t* ret_handle);

#ifdef __cplusplus
}
#endif
