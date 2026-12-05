#include "bmp5_mocks.h"

DEFINE_FAKE_VALUE_FUNC(int8_t, bmp5_init, struct bmp5_dev*);
DEFINE_FAKE_VALUE_FUNC(int8_t, bmp5_soft_reset, struct bmp5_dev*);
DEFINE_FAKE_VALUE_FUNC(int8_t, bmp5_set_power_mode, enum bmp5_powermode, struct bmp5_dev*);
DEFINE_FAKE_VALUE_FUNC(int8_t, bmp5_get_sensor_data, struct bmp5_sensor_data*,
                       const struct bmp5_osr_odr_press_config*, struct bmp5_dev*);
DEFINE_FAKE_VALUE_FUNC(int8_t, bmp5_set_osr_odr_press_config, const struct bmp5_osr_odr_press_config*,
                       struct bmp5_dev*);

namespace ut {
void resetBmp5Mocks() {
    RESET_FAKE(bmp5_init);
    RESET_FAKE(bmp5_soft_reset);
    RESET_FAKE(bmp5_set_power_mode);
    RESET_FAKE(bmp5_get_sensor_data);
    RESET_FAKE(bmp5_set_osr_odr_press_config);
}
} // namespace ut
