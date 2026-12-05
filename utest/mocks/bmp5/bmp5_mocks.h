// fff fakes of the Bosch BMP5 API (components/bmp5api, external library). The real header gives the types.
// Reset with ut::resetBmp5Mocks() in the test fixture.
#pragma once
#include "fff.h"
#include "bmp5.h"

DECLARE_FAKE_VALUE_FUNC(int8_t, bmp5_init, struct bmp5_dev*);
DECLARE_FAKE_VALUE_FUNC(int8_t, bmp5_soft_reset, struct bmp5_dev*);
DECLARE_FAKE_VALUE_FUNC(int8_t, bmp5_set_power_mode, enum bmp5_powermode, struct bmp5_dev*);
DECLARE_FAKE_VALUE_FUNC(int8_t, bmp5_get_sensor_data, struct bmp5_sensor_data*,
                        const struct bmp5_osr_odr_press_config*, struct bmp5_dev*);
DECLARE_FAKE_VALUE_FUNC(int8_t, bmp5_set_osr_odr_press_config, const struct bmp5_osr_odr_press_config*,
                        struct bmp5_dev*);

namespace ut {
void resetBmp5Mocks();
}
