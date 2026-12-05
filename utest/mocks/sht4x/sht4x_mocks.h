// fff fakes of k0i05/esp_sht4x. Reset with ut::resetSht4xMocks() in the test fixture.
#pragma once
#include "fff.h"
#include "sht4x.h"

DECLARE_FAKE_VALUE_FUNC(esp_err_t, sht4x_init, i2c_master_bus_handle_t, const sht4x_config_t*, sht4x_handle_t*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, sht4x_get_measurement, sht4x_handle_t, float*, float*);

namespace ut {
void resetSht4xMocks();
}
