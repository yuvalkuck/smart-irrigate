// fff fakes of the third-party libraries (managed components and components/bmp5api).
// Definitions: ut_thirdparty_mocks.cpp. Reset by ut::resetAll().
#pragma once
#include "fff.h"

#include "bmp5.h"
#include "ds18b20.h"
#include "esp_modbus_master.h"
#include "mqtt_client.h"
#include "onewire_bus.h"
#include "sht4x.h"

// espressif/mqtt
DECLARE_FAKE_VALUE_FUNC(esp_mqtt_client_handle_t, esp_mqtt_client_init, const esp_mqtt_client_config_t*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, esp_mqtt_client_start, esp_mqtt_client_handle_t);
DECLARE_FAKE_VALUE_FUNC(int, esp_mqtt_client_subscribe_single, esp_mqtt_client_handle_t, const char*, int);
DECLARE_FAKE_VALUE_FUNC(int, esp_mqtt_client_publish, esp_mqtt_client_handle_t, const char*, const char*, int, int,
                        int);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, esp_mqtt_client_register_event, esp_mqtt_client_handle_t, esp_mqtt_event_id_t,
                        esp_event_handler_t, void*);

// espressif/esp-modbus
DECLARE_FAKE_VALUE_FUNC(esp_err_t, mbc_master_create_serial, mb_communication_info_t*, void**);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, mbc_master_start, void*);
// the real `const uint16_t` parameter: top-level const is not part of the signature, fff cannot store it
DECLARE_FAKE_VALUE_FUNC(esp_err_t, mbc_master_set_descriptor, void*, const mb_parameter_descriptor_t*, uint16_t);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, mbc_master_send_request, void*, mb_param_request_t*, void*);

// espressif/onewire_bus
DECLARE_FAKE_VALUE_FUNC(esp_err_t, onewire_new_bus_rmt, const onewire_bus_config_t*,
                        const onewire_bus_rmt_config_t*, onewire_bus_handle_t*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, onewire_bus_reset, onewire_bus_handle_t);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, onewire_new_device_iter, onewire_bus_handle_t, onewire_device_iter_handle_t*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, onewire_device_iter_get_next, onewire_device_iter_handle_t, onewire_device_t*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, onewire_del_device_iter, onewire_device_iter_handle_t);

// espressif/ds18b20
DECLARE_FAKE_VALUE_FUNC(esp_err_t, ds18b20_new_device_from_bus, onewire_bus_handle_t, const ds18b20_config_t*,
                        ds18b20_device_handle_t*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, ds18b20_set_resolution, ds18b20_device_handle_t, ds18b20_resolution_t);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, ds18b20_trigger_temperature_conversion, ds18b20_device_handle_t);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, ds18b20_get_temperature, ds18b20_device_handle_t, float*);

// k0i05/esp_sht4x
DECLARE_FAKE_VALUE_FUNC(esp_err_t, sht4x_init, i2c_master_bus_handle_t, const sht4x_config_t*, sht4x_handle_t*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, sht4x_get_measurement, sht4x_handle_t, float*, float*);

// components/bmp5api (Bosch BMP5 API, real header bmp5.h)
DECLARE_FAKE_VALUE_FUNC(int8_t, bmp5_init, struct bmp5_dev*);
DECLARE_FAKE_VALUE_FUNC(int8_t, bmp5_soft_reset, struct bmp5_dev*);
DECLARE_FAKE_VALUE_FUNC(int8_t, bmp5_set_power_mode, enum bmp5_powermode, struct bmp5_dev*);
DECLARE_FAKE_VALUE_FUNC(int8_t, bmp5_get_sensor_data, struct bmp5_sensor_data*,
                        const struct bmp5_osr_odr_press_config*, struct bmp5_dev*);
DECLARE_FAKE_VALUE_FUNC(int8_t, bmp5_set_osr_odr_press_config, const struct bmp5_osr_odr_press_config*,
                        struct bmp5_dev*);

namespace ut {
// RESET_FAKE of every fake above
void resetThirdParty();
} // namespace ut
