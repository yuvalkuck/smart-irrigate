#include "onewire_mocks.h"

DEFINE_FAKE_VALUE_FUNC(esp_err_t, onewire_new_bus_rmt, const onewire_bus_config_t*, const onewire_bus_rmt_config_t*,
                       onewire_bus_handle_t*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, onewire_bus_reset, onewire_bus_handle_t);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, onewire_new_device_iter, onewire_bus_handle_t, onewire_device_iter_handle_t*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, onewire_device_iter_get_next, onewire_device_iter_handle_t, onewire_device_t*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, onewire_del_device_iter, onewire_device_iter_handle_t);

namespace ut {
void resetOnewireMocks() {
    RESET_FAKE(onewire_new_bus_rmt);
    RESET_FAKE(onewire_bus_reset);
    RESET_FAKE(onewire_new_device_iter);
    RESET_FAKE(onewire_device_iter_get_next);
    RESET_FAKE(onewire_del_device_iter);
}
} // namespace ut
