// fff fakes of espressif/ds18b20. Reset with ut::resetDs18b20Mocks() in the test fixture.
#pragma once
#include "fff.h"
#include "ds18b20.h"

DECLARE_FAKE_VALUE_FUNC(esp_err_t, ds18b20_new_device_from_bus, onewire_bus_handle_t, const ds18b20_config_t*,
                        ds18b20_device_handle_t*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, ds18b20_set_resolution, ds18b20_device_handle_t, ds18b20_resolution_t);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, ds18b20_trigger_temperature_conversion, ds18b20_device_handle_t);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, ds18b20_get_temperature, ds18b20_device_handle_t, float*);

namespace ut {
void resetDs18b20Mocks();
}
