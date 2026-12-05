#include "sht4x_mocks.h"

DEFINE_FAKE_VALUE_FUNC(esp_err_t, sht4x_init, i2c_master_bus_handle_t, const sht4x_config_t*, sht4x_handle_t*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, sht4x_get_measurement, sht4x_handle_t, float*, float*);

namespace ut {
void resetSht4xMocks() {
    RESET_FAKE(sht4x_init);
    RESET_FAKE(sht4x_get_measurement);
}
} // namespace ut
