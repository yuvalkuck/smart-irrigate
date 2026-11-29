// components/telemetry/src/sensor_board_temp.cpp: MCP9700A on ADS1115 AIN2, real Ads1115 (ut_ads1115_src)
// against a minimal simulated ADS1115 behind the I2C mocks.
#include "ut_mocks.h"
#include "sensor_board_temp.cpp"

namespace {

i2c_master_bus_handle_t const kBus = reinterpret_cast<i2c_master_bus_handle_t>(0xB05);
i2c_master_dev_handle_t const kDev = reinterpret_cast<i2c_master_dev_handle_t>(0x1115);
int16_t gConversion = 0;
uint16_t gStartConfig = 0;

esp_err_t addDevice(i2c_master_bus_handle_t, const i2c_device_config_t*, i2c_master_dev_handle_t* out) {
    *out = kDev;
    return ESP_OK;
}

esp_err_t transmit(i2c_master_dev_handle_t, const uint8_t* data, size_t size, int) {
    if (size == 3) gStartConfig = static_cast<uint16_t>(data[1] << 8 | data[2]);
    return ESP_OK;
}

// config register reads "conversion done" at once, the conversion register returns gConversion
esp_err_t transmitReceive(i2c_master_dev_handle_t, const uint8_t* w, size_t, uint8_t* r, size_t, int) {
    const uint16_t value = w[0] == 0x01 ? 0x8000 : static_cast<uint16_t>(gConversion);
    r[0] = static_cast<uint8_t>(value >> 8);
    r[1] = static_cast<uint8_t>(value & 0xFF);
    return ESP_OK;
}

class SensorBoardTempTest : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        gConversion = 0;
        gStartConfig = 0;
        i2c_master_bus_add_device_fake.custom_fake = addDevice;
        i2c_master_transmit_fake.custom_fake = transmit;
        i2c_master_transmit_receive_fake.custom_fake = transmitReceive;
    }
    // ADS1115 counts for a voltage at +-2.048 V full scale
    static int16_t counts(float mv) { return static_cast<int16_t>(mv * 32768.0f / 2048.0f); }
    SensorBoardTemp sensor;
    TelemetryData data{};
};

} // namespace

using SensorBoardTempSmoke = SensorBoardTempTest;
using SensorBoardTempDeep = SensorBoardTempTest;

TEST_F(SensorBoardTempSmoke, InitThenRead25C) {
    ASSERT_EQ(sensor.init(kBus), ESP_OK);
    gConversion = counts(750.0f); // 500 mV + 25 * 10 mV
    EXPECT_TRUE(sensor.read(data));
    EXPECT_NEAR(data.board_temperature, 25.0f, 0.01f);
}

TEST_F(SensorBoardTempDeep, OnlineProbesAdsAddress) {
    EXPECT_TRUE(sensor.online(kBus));
    EXPECT_EQ(i2c_master_probe_fake.arg1_val, Ads1115::AddressGnd);
    i2c_master_probe_fake.return_val = ESP_ERR_NOT_FOUND;
    EXPECT_FALSE(sensor.online(kBus));
}

// KNOWN BUG (fails until fixed): pdMS_TO_TICKS(200) (20 at 100 Hz) is passed to i2c_master_probe, whose
// last argument is in milliseconds: the timeout is 20 ms, not the intended 200 ms.
TEST_F(SensorBoardTempDeep, OnlineProbeTimeoutIs200Ms) {
    sensor.online(kBus);
    EXPECT_EQ(i2c_master_probe_fake.arg2_val, 200);
}

TEST_F(SensorBoardTempDeep, ReadsAin2) {
    ASSERT_EQ(sensor.init(kBus), ESP_OK);
    ASSERT_TRUE(sensor.read(data));
    EXPECT_EQ((gStartConfig >> 12) & 0x7, 6u); // MUX 110: AIN2 against GND
}

TEST_F(SensorBoardTempDeep, TransferFunction) {
    ASSERT_EQ(sensor.init(kBus), ESP_OK);
    gConversion = counts(500.0f);
    ASSERT_TRUE(sensor.read(data));
    EXPECT_NEAR(data.board_temperature, 0.0f, 0.01f);
    gConversion = counts(400.0f);
    ASSERT_TRUE(sensor.read(data));
    EXPECT_NEAR(data.board_temperature, -10.0f, 0.01f);
    gConversion = counts(1500.0f);
    ASSERT_TRUE(sensor.read(data));
    EXPECT_NEAR(data.board_temperature, 100.0f, 0.01f);
}

TEST_F(SensorBoardTempDeep, InitFailureKeepsSensorOff) {
    i2c_master_probe_fake.return_val = ESP_ERR_NOT_FOUND;
    EXPECT_EQ(sensor.init(kBus), ESP_ERR_NOT_FOUND);
    EXPECT_FALSE(sensor.read(data));
}

TEST_F(SensorBoardTempDeep, ReadBeforeInitIsFalse) {
    EXPECT_FALSE(sensor.read(data));
    EXPECT_EQ(i2c_master_transmit_fake.call_count, 0u);
}

TEST_F(SensorBoardTempDeep, ReadAdcErrorIsFalse) {
    ASSERT_EQ(sensor.init(kBus), ESP_OK);
    i2c_master_transmit_fake.custom_fake = nullptr;
    i2c_master_transmit_fake.return_val = ESP_ERR_TIMEOUT;
    data.board_temperature = 42.0f;
    EXPECT_FALSE(sensor.read(data));
    EXPECT_FLOAT_EQ(data.board_temperature, 42.0f);
    EXPECT_TRUE(ut::logged("board temperature read failed: ESP_ERR_TIMEOUT", 'E'));
}
