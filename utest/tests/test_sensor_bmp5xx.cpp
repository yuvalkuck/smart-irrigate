// components/telemetry/src/sensor_bmp5xx.cpp (included: static device, the Bosch API callbacks).
// The Bosch BMP5 API (components/bmp5api) is faked; its real header gives the types.
#include <algorithm>
#include "ut_mocks.h"
#include "bmp5_mocks.h"
#include "sensor_bmp5xx.cpp"

namespace {

i2c_master_bus_handle_t const kBus = reinterpret_cast<i2c_master_bus_handle_t>(0xB05);
i2c_master_dev_handle_t const kDev = reinterpret_cast<i2c_master_dev_handle_t>(0x581);
std::vector<uint8_t> gWritten;

esp_err_t addDevice(i2c_master_bus_handle_t, const i2c_device_config_t*, i2c_master_dev_handle_t* out) {
    *out = kDev;
    return ESP_OK;
}

esp_err_t transmit(i2c_master_dev_handle_t, const uint8_t* data, size_t size, int) {
    gWritten.assign(data, data + size);
    return ESP_OK;
}

class SensorBmp5xxTest : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        ut::resetBmp5Mocks();
        bmp581_handle = nullptr;
        bmp5_sensor.intf_ptr = nullptr;
        osr_odr_cfg = {};
        gWritten.clear();
        i2c_master_bus_add_device_fake.custom_fake = addDevice;
        i2c_master_transmit_fake.custom_fake = transmit;
    }
    SensorBMP5xx sensor;
    TelemetryData data{};
};

} // namespace

using SensorBmp5xxSmoke = SensorBmp5xxTest;
using SensorBmp5xxDeep = SensorBmp5xxTest;

TEST_F(SensorBmp5xxSmoke, InitThenReadPressure) {
    ASSERT_EQ(sensor.init(kBus), BMP5_OK);
    bmp5_get_sensor_data_fake.custom_fake = [](bmp5_sensor_data* d, const bmp5_osr_odr_press_config*,
                                               bmp5_dev*) -> int8_t {
        d->pressure = 101325.0f;
        d->temperature = 20.0f;
        return BMP5_OK;
    };
    EXPECT_TRUE(sensor.read(data));
    EXPECT_FLOAT_EQ(data.air_pressure, 101325.0f);
}

TEST_F(SensorBmp5xxDeep, OnlineProbesSecondaryAddress) {
    EXPECT_TRUE(sensor.online(kBus));
    EXPECT_EQ(i2c_master_probe_fake.arg1_val, BMP5_I2C_ADDR_SEC);
    i2c_master_probe_fake.return_val = ESP_ERR_NOT_FOUND;
    EXPECT_FALSE(sensor.online(kBus));
}

TEST_F(SensorBmp5xxDeep, InitSequenceAndSettings) {
    ASSERT_EQ(sensor.init(kBus), BMP5_OK);
    EXPECT_EQ(bmp5_sensor.intf_ptr, kDev);
    EXPECT_EQ(bmp5_soft_reset_fake.call_count, 1u);
    EXPECT_EQ(bmp5_init_fake.call_count, 1u);
    EXPECT_EQ(osr_odr_cfg.osr_t, BMP5_OVERSAMPLING_2X);
    EXPECT_EQ(osr_odr_cfg.osr_p, BMP5_OVERSAMPLING_16X);
    EXPECT_EQ(osr_odr_cfg.press_en, BMP5_ENABLE);
    EXPECT_EQ(osr_odr_cfg.odr, BMP5_ODR_50_HZ);
    EXPECT_EQ(bmp5_set_osr_odr_press_config_fake.arg0_val, &osr_odr_cfg);
    EXPECT_EQ(bmp5_set_power_mode_fake.arg0_val, BMP5_POWERMODE_NORMAL);
    EXPECT_LT(ut::callPos(bmp5_soft_reset), ut::callPos(bmp5_init));
    EXPECT_LT(ut::callPos(bmp5_init), ut::callPos(bmp5_set_osr_odr_press_config));
    EXPECT_LT(ut::callPos(bmp5_set_osr_odr_press_config), ut::callPos(bmp5_set_power_mode));
    EXPECT_NE(ut::callPos(bmp5_set_power_mode), SIZE_MAX);
}

TEST_F(SensorBmp5xxDeep, InitDeviceConfig) {
    ASSERT_EQ(sensor.init(kBus), BMP5_OK);
    EXPECT_EQ(bmp581_config.device_address, BMP5_I2C_ADDR_SEC);
    EXPECT_EQ(bmp581_config.scl_speed_hz, 100000u);
    EXPECT_EQ(i2c_master_bus_add_device_fake.arg1_val, &bmp581_config);
}

TEST_F(SensorBmp5xxDeep, InitAddDeviceFailureAborts) {
    i2c_master_bus_add_device_fake.custom_fake = nullptr;
    i2c_master_bus_add_device_fake.return_val = ESP_ERR_NO_MEM;
    EXPECT_THROW(sensor.init(kBus), ut::EspErrorCheck);
}

TEST_F(SensorBmp5xxDeep, InitStepFailuresReturnBoschCode) {
    bmp5_soft_reset_fake.return_val = BMP5_E_COM_FAIL;
    EXPECT_EQ(sensor.init(kBus), BMP5_E_COM_FAIL);
    EXPECT_EQ(bmp5_init_fake.call_count, 0u);
    EXPECT_FALSE(sensor.read(data));

    SetUp();
    bmp5_init_fake.return_val = BMP5_E_DEV_NOT_FOUND;
    EXPECT_EQ(sensor.init(kBus), BMP5_E_DEV_NOT_FOUND);

    SetUp();
    bmp5_set_osr_odr_press_config_fake.return_val = BMP5_E_INVALID_POWERMODE;
    EXPECT_EQ(sensor.init(kBus), BMP5_E_INVALID_POWERMODE);
    EXPECT_EQ(bmp5_set_power_mode_fake.call_count, 0u);
}

TEST_F(SensorBmp5xxDeep, PowerModeFailureStillMarksInitialized) {
    bmp5_set_power_mode_fake.return_val = BMP5_E_COM_FAIL;
    EXPECT_EQ(sensor.init(kBus), BMP5_E_COM_FAIL);
    EXPECT_TRUE(sensor.read(data)); // current behaviour: initialized_ is set before the return
}

// KNOWN BUG (fails until fixed): initialized_ is set even when bmp5_set_power_mode failed, so read() then
// talks to a sensor that is not in normal mode.
TEST_F(SensorBmp5xxDeep, PowerModeFailureLeavesSensorOff) {
    bmp5_set_power_mode_fake.return_val = BMP5_E_COM_FAIL;
    EXPECT_EQ(sensor.init(kBus), BMP5_E_COM_FAIL);
    EXPECT_FALSE(sensor.read(data));
    EXPECT_EQ(bmp5_get_sensor_data_fake.call_count, 0u);
}

// KNOWN BUG (fails until fixed): pdMS_TO_TICKS(200) (20 at 100 Hz) is passed to i2c_master_probe, whose
// last argument is in milliseconds: the timeout is 20 ms, not the intended 200 ms.
TEST_F(SensorBmp5xxDeep, OnlineProbeTimeoutIs200Ms) {
    sensor.online(kBus);
    EXPECT_EQ(i2c_master_probe_fake.arg2_val, 200);
}

TEST_F(SensorBmp5xxDeep, ReadBeforeInitIsFalse) {
    EXPECT_FALSE(sensor.read(data));
    EXPECT_EQ(bmp5_get_sensor_data_fake.call_count, 0u);
}

TEST_F(SensorBmp5xxDeep, ReadErrorIsFalse) {
    ASSERT_EQ(sensor.init(kBus), BMP5_OK);
    data.air_pressure = 1.0f;
    bmp5_get_sensor_data_fake.return_val = BMP5_E_COM_FAIL;
    EXPECT_FALSE(sensor.read(data));
    EXPECT_FLOAT_EQ(data.air_pressure, 1.0f);
}

TEST_F(SensorBmp5xxDeep, ConvertEspToBmp5) {
    EXPECT_EQ(convertEspToBmp5(ESP_OK), BMP5_OK);
    EXPECT_EQ(convertEspToBmp5(ESP_ERR_INVALID_ARG), BMP5_E_NULL_PTR);
    EXPECT_EQ(convertEspToBmp5(ESP_ERR_TIMEOUT), BMP5_E_COM_FAIL);
    EXPECT_EQ(convertEspToBmp5(ESP_FAIL), BMP5_E_COM_FAIL);
    EXPECT_EQ(convertEspToBmp5(ESP_ERR_NOT_FOUND), BMP5_E_DEV_NOT_FOUND);
    EXPECT_EQ(convertEspToBmp5(ESP_ERR_NOT_SUPPORTED), BMP5_E_INVALID_POWERMODE);
    EXPECT_EQ(convertEspToBmp5(ESP_ERR_NO_MEM), BMP5_E_COM_FAIL);
}

TEST_F(SensorBmp5xxDeep, I2cReadCallback) {
    uint8_t buf[3];
    EXPECT_EQ(esp_bmp581_i2c_read(0x1D, buf, 3, kDev), BMP5_OK);
    EXPECT_EQ(i2c_master_transmit_receive_fake.arg0_val, kDev);
    EXPECT_EQ(i2c_master_transmit_receive_fake.arg2_val, 1u);
    EXPECT_EQ(i2c_master_transmit_receive_fake.arg3_val, buf);
    EXPECT_EQ(i2c_master_transmit_receive_fake.arg4_val, 3u);
    EXPECT_EQ(i2c_master_transmit_receive_fake.arg5_val, -1);
}

TEST_F(SensorBmp5xxDeep, I2cReadCallbackErrors) {
    uint8_t buf[1];
    EXPECT_EQ(esp_bmp581_i2c_read(0, buf, 1, nullptr), BMP5_E_NULL_PTR);
    EXPECT_EQ(esp_bmp581_i2c_read(0, nullptr, 1, kDev), BMP5_E_NULL_PTR);
    i2c_master_transmit_receive_fake.return_val = ESP_ERR_NOT_FOUND;
    EXPECT_EQ(esp_bmp581_i2c_read(0, buf, 1, kDev), BMP5_E_DEV_NOT_FOUND);
}

TEST_F(SensorBmp5xxDeep, I2cWriteCallbackPrependsRegister) {
    const uint8_t payload[] = {0xAA, 0xBB};
    EXPECT_EQ(esp_bmp581_i2c_write(0x36, payload, 2, kDev), BMP5_OK);
    EXPECT_EQ(gWritten, (std::vector<uint8_t>{0x36, 0xAA, 0xBB}));
}

TEST_F(SensorBmp5xxDeep, I2cWriteCallbackErrors) {
    const uint8_t payload[32] = {};
    EXPECT_EQ(esp_bmp581_i2c_write(0, payload, 1, nullptr), BMP5_E_NULL_PTR);
    EXPECT_EQ(esp_bmp581_i2c_write(0, nullptr, 1, kDev), BMP5_E_NULL_PTR);
    EXPECT_EQ(esp_bmp581_i2c_write(0, payload, 32, kDev), BMP5_E_COM_FAIL); // 33 bytes with the register
    EXPECT_EQ(i2c_master_transmit_fake.call_count, 0u);
    EXPECT_EQ(esp_bmp581_i2c_write(0, payload, 31, kDev), BMP5_OK); // 32 bytes fill the buffer
    EXPECT_EQ(gWritten.size(), 32u);
    i2c_master_transmit_fake.custom_fake = nullptr;
    i2c_master_transmit_fake.return_val = ESP_ERR_TIMEOUT;
    EXPECT_EQ(esp_bmp581_i2c_write(0, payload, 1, kDev), BMP5_E_COM_FAIL);
}

TEST_F(SensorBmp5xxDeep, DelayCallback) {
    esp_bmp581_delay_us(10, nullptr); // raised to 5 ms busy wait
    EXPECT_EQ(esp_rom_delay_us_fake.arg0_val, 5000u);
    esp_bmp581_delay_us(9999, nullptr);
    EXPECT_EQ(esp_rom_delay_us_fake.arg0_val, 9999u);
    EXPECT_EQ(vTaskDelay_fake.call_count, 0u);
    esp_bmp581_delay_us(10001, nullptr); // 11 ms rounded up, 1 tick at 100 Hz
    EXPECT_EQ(vTaskDelay_fake.call_count, 1u);
    EXPECT_EQ(vTaskDelay_fake.arg0_val, pdMS_TO_TICKS(11));
}
