// components/telemetry/src/sensor_sht4x.cpp (included: static driver handle and config).
#include "ut_mocks.h"
#include "sht4x_mocks.h"
#include "sensor_sht4x.cpp"

namespace {

i2c_master_bus_handle_t const kBus = reinterpret_cast<i2c_master_bus_handle_t>(0xB05);
sht4x_handle_t const kSht = reinterpret_cast<sht4x_handle_t>(0x541);

esp_err_t shtInit(i2c_master_bus_handle_t, const sht4x_config_t*, sht4x_handle_t* out) {
    *out = kSht;
    return ESP_OK;
}

esp_err_t measure(sht4x_handle_t, float* t, float* h) {
    *t = 21.5f;
    *h = 55.25f;
    return ESP_OK;
}

class SensorSht4xTest : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        ut::resetSht4xMocks();
        sht41_handle = nullptr;
        sht4x_init_fake.custom_fake = shtInit;
        sht4x_get_measurement_fake.custom_fake = measure;
    }
    SensorSHT4x sensor;
    TelemetryData data{};
};

} // namespace

using SensorSht4xSmoke = SensorSht4xTest;
using SensorSht4xDeep = SensorSht4xTest;

TEST_F(SensorSht4xSmoke, InitThenRead) {
    ASSERT_EQ(sensor.init(kBus), ESP_OK);
    EXPECT_TRUE(sensor.read(data));
    EXPECT_FLOAT_EQ(data.air_temperature, 21.5f);
    EXPECT_FLOAT_EQ(data.air_humidity, 55.25f);
}

TEST_F(SensorSht4xDeep, OnlineProbesLowAddress) {
    EXPECT_TRUE(sensor.online(kBus));
    EXPECT_EQ(i2c_master_probe_fake.arg0_val, kBus);
    EXPECT_EQ(i2c_master_probe_fake.arg1_val, 0x44);
    EXPECT_EQ(i2c_master_probe_fake.arg2_val, 20); // pdMS_TO_TICKS(200) at 100 Hz, passed as ms
    i2c_master_probe_fake.return_val = ESP_ERR_NOT_FOUND;
    EXPECT_FALSE(sensor.online(kBus));
}

// KNOWN BUG (fails until fixed): pdMS_TO_TICKS(200) (20 at 100 Hz) is passed to i2c_master_probe, whose
// last argument is in milliseconds: the timeout is 20 ms, not the intended 200 ms.
TEST_F(SensorSht4xDeep, OnlineProbeTimeoutIs200Ms) {
    sensor.online(kBus);
    EXPECT_EQ(i2c_master_probe_fake.arg2_val, 200);
}

TEST_F(SensorSht4xDeep, InitConfig) {
    static sht4x_config_t seen;
    sht4x_init_fake.custom_fake = [](i2c_master_bus_handle_t, const sht4x_config_t* c, sht4x_handle_t* out) {
        seen = *c;
        *out = kSht;
        return ESP_OK;
    };
    ASSERT_EQ(sensor.init(kBus), ESP_OK);
    EXPECT_EQ(sht4x_init_fake.arg0_val, kBus);
    EXPECT_EQ(seen.i2c_address, 0x44);
    EXPECT_EQ(seen.i2c_clock_speed, 100000u);
    EXPECT_EQ(seen.repeat_mode, SHT4X_REPEAT_HIGH);
    EXPECT_EQ(seen.heater_mode, SHT4X_HEATER_OFF);
}

TEST_F(SensorSht4xDeep, InitFailureAborts) {
    sht4x_init_fake.custom_fake = nullptr;
    sht4x_init_fake.return_val = ESP_ERR_TIMEOUT;
    EXPECT_THROW(sensor.init(kBus), ut::EspErrorCheck);
    EXPECT_FALSE(sensor.read(data));
}

TEST_F(SensorSht4xDeep, ReadBeforeInitIsFalse) {
    EXPECT_FALSE(sensor.read(data));
    EXPECT_EQ(sht4x_get_measurement_fake.call_count, 0u);
}

TEST_F(SensorSht4xDeep, ReadUsesDriverHandle) {
    ASSERT_EQ(sensor.init(kBus), ESP_OK);
    sensor.read(data);
    EXPECT_EQ(sht4x_get_measurement_fake.arg0_val, kSht);
}

TEST_F(SensorSht4xDeep, ReadErrorIsFalse) {
    ASSERT_EQ(sensor.init(kBus), ESP_OK);
    sht4x_get_measurement_fake.custom_fake = nullptr;
    sht4x_get_measurement_fake.return_val = ESP_ERR_INVALID_CRC;
    EXPECT_FALSE(sensor.read(data));
}
