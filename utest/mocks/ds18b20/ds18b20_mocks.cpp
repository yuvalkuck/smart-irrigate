#include "ds18b20_mocks.h"

DEFINE_FAKE_VALUE_FUNC(esp_err_t, ds18b20_new_device_from_bus, onewire_bus_handle_t, const ds18b20_config_t*,
                       ds18b20_device_handle_t*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, ds18b20_set_resolution, ds18b20_device_handle_t, ds18b20_resolution_t);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, ds18b20_trigger_temperature_conversion, ds18b20_device_handle_t);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, ds18b20_get_temperature, ds18b20_device_handle_t, float*);

namespace ut {
void resetDs18b20Mocks() {
    RESET_FAKE(ds18b20_new_device_from_bus);
    RESET_FAKE(ds18b20_set_resolution);
    RESET_FAKE(ds18b20_trigger_temperature_conversion);
    RESET_FAKE(ds18b20_get_temperature);
}
} // namespace ut
