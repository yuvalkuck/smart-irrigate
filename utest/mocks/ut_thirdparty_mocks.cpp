#include "ut_thirdparty_mocks.h"

DEFINE_FAKE_VALUE_FUNC(esp_mqtt_client_handle_t, esp_mqtt_client_init, const esp_mqtt_client_config_t*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, esp_mqtt_client_start, esp_mqtt_client_handle_t);
DEFINE_FAKE_VALUE_FUNC(int, esp_mqtt_client_subscribe_single, esp_mqtt_client_handle_t, const char*, int);
DEFINE_FAKE_VALUE_FUNC(int, esp_mqtt_client_publish, esp_mqtt_client_handle_t, const char*, const char*, int, int,
                       int);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, esp_mqtt_client_register_event, esp_mqtt_client_handle_t, esp_mqtt_event_id_t,
                       esp_event_handler_t, void*);

DEFINE_FAKE_VALUE_FUNC(esp_err_t, mbc_master_create_serial, mb_communication_info_t*, void**);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, mbc_master_start, void*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, mbc_master_set_descriptor, void*, const mb_parameter_descriptor_t*, uint16_t);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, mbc_master_send_request, void*, mb_param_request_t*, void*);

DEFINE_FAKE_VALUE_FUNC(esp_err_t, onewire_new_bus_rmt, const onewire_bus_config_t*, const onewire_bus_rmt_config_t*,
                       onewire_bus_handle_t*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, onewire_bus_reset, onewire_bus_handle_t);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, onewire_new_device_iter, onewire_bus_handle_t, onewire_device_iter_handle_t*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, onewire_device_iter_get_next, onewire_device_iter_handle_t, onewire_device_t*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, onewire_del_device_iter, onewire_device_iter_handle_t);

DEFINE_FAKE_VALUE_FUNC(esp_err_t, ds18b20_new_device_from_bus, onewire_bus_handle_t, const ds18b20_config_t*,
                       ds18b20_device_handle_t*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, ds18b20_set_resolution, ds18b20_device_handle_t, ds18b20_resolution_t);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, ds18b20_trigger_temperature_conversion, ds18b20_device_handle_t);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, ds18b20_get_temperature, ds18b20_device_handle_t, float*);

DEFINE_FAKE_VALUE_FUNC(esp_err_t, sht4x_init, i2c_master_bus_handle_t, const sht4x_config_t*, sht4x_handle_t*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, sht4x_get_measurement, sht4x_handle_t, float*, float*);

DEFINE_FAKE_VALUE_FUNC(int8_t, bmp5_init, struct bmp5_dev*);
DEFINE_FAKE_VALUE_FUNC(int8_t, bmp5_soft_reset, struct bmp5_dev*);
DEFINE_FAKE_VALUE_FUNC(int8_t, bmp5_set_power_mode, enum bmp5_powermode, struct bmp5_dev*);
DEFINE_FAKE_VALUE_FUNC(int8_t, bmp5_get_sensor_data, struct bmp5_sensor_data*,
                       const struct bmp5_osr_odr_press_config*, struct bmp5_dev*);
DEFINE_FAKE_VALUE_FUNC(int8_t, bmp5_set_osr_odr_press_config, const struct bmp5_osr_odr_press_config*,
                       struct bmp5_dev*);

namespace ut {
void resetThirdParty() {
    RESET_FAKE(esp_mqtt_client_init);
    RESET_FAKE(esp_mqtt_client_start);
    RESET_FAKE(esp_mqtt_client_subscribe_single);
    RESET_FAKE(esp_mqtt_client_publish);
    RESET_FAKE(esp_mqtt_client_register_event);

    RESET_FAKE(mbc_master_create_serial);
    RESET_FAKE(mbc_master_start);
    RESET_FAKE(mbc_master_set_descriptor);
    RESET_FAKE(mbc_master_send_request);

    RESET_FAKE(onewire_new_bus_rmt);
    RESET_FAKE(onewire_bus_reset);
    RESET_FAKE(onewire_new_device_iter);
    RESET_FAKE(onewire_device_iter_get_next);
    RESET_FAKE(onewire_del_device_iter);

    RESET_FAKE(ds18b20_new_device_from_bus);
    RESET_FAKE(ds18b20_set_resolution);
    RESET_FAKE(ds18b20_trigger_temperature_conversion);
    RESET_FAKE(ds18b20_get_temperature);

    RESET_FAKE(sht4x_init);
    RESET_FAKE(sht4x_get_measurement);

    RESET_FAKE(bmp5_init);
    RESET_FAKE(bmp5_soft_reset);
    RESET_FAKE(bmp5_set_power_mode);
    RESET_FAKE(bmp5_get_sensor_data);
    RESET_FAKE(bmp5_set_osr_odr_press_config);
}
} // namespace ut
