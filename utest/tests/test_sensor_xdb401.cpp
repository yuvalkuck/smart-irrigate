// components/telemetry/src/sensor_xdb401.cpp (included: static ADC handles).
#include "ut_mocks.h"
#include "sensor_xdb401.cpp"

namespace {

adc_oneshot_unit_handle_t const kAdc = reinterpret_cast<adc_oneshot_unit_handle_t>(0xADC);
adc_cali_handle_t const kCali = reinterpret_cast<adc_cali_handle_t>(0xCA1);
periph_adc_config_t gAdcConfig;
int gMilliVolts = 0; // calibrated voltage at the ADC pin

esp_err_t createCali(const adc_cali_curve_fitting_config_t*, adc_cali_handle_t* out) {
    *out = kCali;
    return ESP_OK;
}

esp_err_t toVoltage(adc_cali_handle_t, int, int* mv) {
    *mv = gMilliVolts;
    return ESP_OK;
}

class SensorXdb401Test : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        dev_handle = nullptr;
        bus_handle = nullptr;
        gAdcConfig = {};
        gAdcConfig.cfg.oneshot.channel_id = ADC_CHANNEL_2;
        gAdcConfig.cfg.oneshot.unit_cfg.unit_id = ADC_UNIT_1;
        ut::board.configs["adc_pressure"] = &gAdcConfig;
        adc_cali_create_scheme_curve_fitting_fake.custom_fake = createCali;
        adc_cali_raw_to_voltage_fake.custom_fake = toVoltage;
    }
    // the pressure for a sensor output (before the 1.8k/3k divider)
    float readAtSensorMilliVolts(float sensorMv) {
        gMilliVolts = static_cast<int>(sensorMv * 3000.0f / 4800.0f + 0.5f);
        TelemetryData data{};
        EXPECT_TRUE(sensor.read(data));
        return data.water_pressure;
    }
    SensorXDB4xx sensor;
};

} // namespace

using SensorXdb401Smoke = SensorXdb401Test;
using SensorXdb401Deep = SensorXdb401Test;

TEST_F(SensorXdb401Smoke, InitThenReadHalfScale) {
    ASSERT_EQ(sensor.init(kAdc), ESP_OK);
    EXPECT_NEAR(readAtSensorMilliVolts(2500.0f), 0.5f, 0.001f);
}

TEST_F(SensorXdb401Deep, OnlineReadsBoardChannel) {
    EXPECT_TRUE(sensor.online(kAdc));
    EXPECT_EQ(adc_oneshot_read_fake.arg0_val, kAdc);
    EXPECT_EQ(adc_oneshot_read_fake.arg1_val, ADC_CHANNEL_2);
    adc_oneshot_read_fake.return_val = ESP_FAIL;
    EXPECT_FALSE(sensor.online(kAdc));
}

TEST_F(SensorXdb401Deep, InitConfiguresChannelAndCalibration) {
    static adc_oneshot_chan_cfg_t chan;
    static adc_cali_curve_fitting_config_t cali;
    adc_oneshot_config_channel_fake.custom_fake = [](adc_oneshot_unit_handle_t, adc_channel_t,
                                                     const adc_oneshot_chan_cfg_t* c) -> esp_err_t {
        chan = *c;
        return ESP_OK;
    };
    adc_cali_create_scheme_curve_fitting_fake.custom_fake = [](const adc_cali_curve_fitting_config_t* c,
                                                               adc_cali_handle_t* out) -> esp_err_t {
        cali = *c;
        *out = kCali;
        return ESP_OK;
    };
    ASSERT_EQ(sensor.init(kAdc), ESP_OK);
    EXPECT_EQ(adc_oneshot_config_channel_fake.arg1_val, ADC_CHANNEL_2);
    EXPECT_EQ(chan.atten, ADC_ATTEN_DB_12);
    EXPECT_EQ(chan.bitwidth, ADC_BITWIDTH_DEFAULT);
    EXPECT_EQ(cali.unit_id, ADC_UNIT_1);
    EXPECT_EQ(cali.chan, ADC_CHANNEL_2);
    EXPECT_EQ(cali.atten, ADC_ATTEN_DB_12);
}

TEST_F(SensorXdb401Deep, InitCalibrationFailure) {
    adc_cali_create_scheme_curve_fitting_fake.custom_fake = nullptr;
    adc_cali_create_scheme_curve_fitting_fake.return_val = ESP_ERR_NOT_SUPPORTED;
    EXPECT_EQ(sensor.init(kAdc), ESP_ERR_NOT_SUPPORTED);
    TelemetryData data{};
    EXPECT_FALSE(sensor.read(data));
}

TEST_F(SensorXdb401Deep, InitChannelFailureAborts) {
    adc_oneshot_config_channel_fake.return_val = ESP_ERR_INVALID_ARG;
    EXPECT_THROW(sensor.init(kAdc), ut::EspErrorCheck);
}

TEST_F(SensorXdb401Deep, MissingBoardPeripheralAborts) {
    ut::board.configs.clear();
    EXPECT_THROW(sensor.online(kAdc), ut::EspErrorCheck);
}

TEST_F(SensorXdb401Deep, TransferFunctionAndClamp) {
    ASSERT_EQ(sensor.init(kAdc), ESP_OK);
    EXPECT_NEAR(readAtSensorMilliVolts(500.0f), 0.0f, 0.001f);
    EXPECT_NEAR(readAtSensorMilliVolts(4500.0f), 1.0f, 0.001f);
    EXPECT_NEAR(readAtSensorMilliVolts(1500.0f), 0.25f, 0.001f);
    EXPECT_FLOAT_EQ(readAtSensorMilliVolts(0.0f), 0.0f);    // below 0.5 V clamps to 0 MPa
    EXPECT_FLOAT_EQ(readAtSensorMilliVolts(5000.0f), 1.0f); // above 4.5 V clamps to 1 MPa
}

TEST_F(SensorXdb401Deep, ReadBeforeInitIsFalse) {
    TelemetryData data{};
    EXPECT_FALSE(sensor.read(data));
    EXPECT_EQ(adc_oneshot_read_fake.call_count, 0u);
}

// KNOWN BUG (fails until fixed): read() uses ESP_ERROR_CHECK, one failed ADC sample aborts the device.
// SensorWind::read returns false in the same case.
TEST_F(SensorXdb401Deep, ReadAdcFailureIsFalse) {
    ASSERT_EQ(sensor.init(kAdc), ESP_OK);
    adc_oneshot_read_fake.return_val = ESP_ERR_TIMEOUT;
    TelemetryData data{};
    bool ok = true;
    EXPECT_NO_THROW(ok = sensor.read(data));
    EXPECT_FALSE(ok);
}

// KNOWN BUG (fails until fixed): same, for the calibration conversion.
TEST_F(SensorXdb401Deep, ReadCalibrationFailureIsFalse) {
    ASSERT_EQ(sensor.init(kAdc), ESP_OK);
    adc_cali_raw_to_voltage_fake.custom_fake = nullptr;
    adc_cali_raw_to_voltage_fake.return_val = ESP_ERR_INVALID_ARG;
    TelemetryData data{};
    bool ok = true;
    EXPECT_NO_THROW(ok = sensor.read(data));
    EXPECT_FALSE(ok);
}

TEST_F(SensorXdb401Deep, ReadAdcFailureAborts) {
    ASSERT_EQ(sensor.init(kAdc), ESP_OK);
    adc_oneshot_read_fake.return_val = ESP_ERR_TIMEOUT;
    TelemetryData data{};
    EXPECT_THROW(sensor.read(data), ut::EspErrorCheck); // read uses ESP_ERROR_CHECK, a failed sample aborts
}

TEST_F(SensorXdb401Deep, ReadCalibrationFailureAborts) {
    ASSERT_EQ(sensor.init(kAdc), ESP_OK);
    adc_cali_raw_to_voltage_fake.custom_fake = nullptr;
    adc_cali_raw_to_voltage_fake.return_val = ESP_ERR_INVALID_ARG;
    TelemetryData data{};
    EXPECT_THROW(sensor.read(data), ut::EspErrorCheck);
}
