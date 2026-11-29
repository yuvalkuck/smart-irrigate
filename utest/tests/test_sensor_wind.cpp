// components/telemetry/src/sensor_wind.cpp (included: static ADC handles).
#include "ut_mocks.h"
#include "sensor_wind.cpp"

namespace {

adc_oneshot_unit_handle_t const kAdc = reinterpret_cast<adc_oneshot_unit_handle_t>(0xADC);
adc_cali_handle_t const kCali = reinterpret_cast<adc_cali_handle_t>(0xCA1);
periph_adc_config_t gAdcConfig;
int gMilliVolts = 0;

esp_err_t createCali(const adc_cali_curve_fitting_config_t*, adc_cali_handle_t* out) {
    *out = kCali;
    return ESP_OK;
}

esp_err_t toVoltage(adc_cali_handle_t, int, int* mv) {
    *mv = gMilliVolts;
    return ESP_OK;
}

class SensorWindTest : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        dev_handle = nullptr;
        bus_handle = nullptr;
        gAdcConfig = {};
        gAdcConfig.cfg.oneshot.channel_id = ADC_CHANNEL_2; // pressure channel, wind has its own
        gAdcConfig.cfg.oneshot.unit_cfg.unit_id = ADC_UNIT_1;
        ut::board.configs["adc_pressure"] = &gAdcConfig;
        adc_cali_create_scheme_curve_fitting_fake.custom_fake = createCali;
        adc_cali_raw_to_voltage_fake.custom_fake = toVoltage;
    }
    float readAtSensorMilliVolts(float sensorMv) {
        gMilliVolts = static_cast<int>(sensorMv * 3000.0f / 4800.0f + 0.5f);
        TelemetryData data{};
        EXPECT_TRUE(sensor.read(data));
        return data.wind_speed;
    }
    SensorWind sensor;
};

} // namespace

using SensorWindSmoke = SensorWindTest;
using SensorWindDeep = SensorWindTest;

TEST_F(SensorWindSmoke, InitThenRead) {
    ASSERT_EQ(sensor.init(kAdc), ESP_OK);
    EXPECT_NEAR(readAtSensorMilliVolts(2500.0f), 15.0f, 0.01f);
}

TEST_F(SensorWindDeep, UsesWindExpansionChannel) {
    EXPECT_TRUE(sensor.online(kAdc));
    EXPECT_EQ(adc_oneshot_read_fake.arg1_val, ADC_CHANNEL_3); // WIND_EXPANSION_Channel of firebeetle2_c6
    ASSERT_EQ(sensor.init(kAdc), ESP_OK);
    EXPECT_EQ(adc_oneshot_config_channel_fake.arg1_val, ADC_CHANNEL_3);
}

TEST_F(SensorWindDeep, CalibrationOnBoardAdcUnit) {
    static adc_cali_curve_fitting_config_t cali;
    gAdcConfig.cfg.oneshot.unit_cfg.unit_id = ADC_UNIT_2;
    adc_cali_create_scheme_curve_fitting_fake.custom_fake = [](const adc_cali_curve_fitting_config_t* c,
                                                               adc_cali_handle_t* out) -> esp_err_t {
        cali = *c;
        *out = kCali;
        return ESP_OK;
    };
    ASSERT_EQ(sensor.init(kAdc), ESP_OK);
    EXPECT_EQ(cali.unit_id, ADC_UNIT_2);
    EXPECT_EQ(cali.chan, ADC_CHANNEL_3);
    EXPECT_EQ(cali.atten, ADC_ATTEN_DB_12);
}

TEST_F(SensorWindDeep, OnlineFailure) {
    adc_oneshot_read_fake.return_val = ESP_FAIL;
    EXPECT_FALSE(sensor.online(kAdc));
    EXPECT_TRUE(ut::logged("[FAIL]", 'E'));
}

TEST_F(SensorWindDeep, InitCalibrationFailure) {
    adc_cali_create_scheme_curve_fitting_fake.custom_fake = nullptr;
    adc_cali_create_scheme_curve_fitting_fake.return_val = ESP_ERR_NOT_SUPPORTED;
    EXPECT_EQ(sensor.init(kAdc), ESP_ERR_NOT_SUPPORTED);
    TelemetryData data{};
    EXPECT_FALSE(sensor.read(data));
}

TEST_F(SensorWindDeep, InitChannelFailureAborts) {
    adc_oneshot_config_channel_fake.return_val = ESP_ERR_INVALID_ARG;
    EXPECT_THROW(sensor.init(kAdc), ut::EspErrorCheck);
}

TEST_F(SensorWindDeep, TransferFunctionAndClamp) {
    ASSERT_EQ(sensor.init(kAdc), ESP_OK);
    EXPECT_FLOAT_EQ(readAtSensorMilliVolts(0.0f), 0.0f);
    EXPECT_NEAR(readAtSensorMilliVolts(5000.0f), 30.0f, 0.01f);
    EXPECT_NEAR(readAtSensorMilliVolts(1000.0f), 6.0f, 0.01f);
    EXPECT_FLOAT_EQ(readAtSensorMilliVolts(6000.0f), 30.0f); // clamps at 5 V
}

TEST_F(SensorWindDeep, ReadBeforeInitIsFalse) {
    TelemetryData data{};
    EXPECT_FALSE(sensor.read(data));
}

TEST_F(SensorWindDeep, ReadAdcFailureIsFalse) {
    ASSERT_EQ(sensor.init(kAdc), ESP_OK);
    adc_oneshot_read_fake.return_val = ESP_ERR_TIMEOUT;
    TelemetryData data{};
    EXPECT_FALSE(sensor.read(data));
    EXPECT_TRUE(ut::logged("ADC read failed", 'E'));
}

TEST_F(SensorWindDeep, ReadCalibrationFailureIsFalse) {
    ASSERT_EQ(sensor.init(kAdc), ESP_OK);
    adc_cali_raw_to_voltage_fake.custom_fake = nullptr;
    adc_cali_raw_to_voltage_fake.return_val = ESP_FAIL;
    TelemetryData data{};
    EXPECT_FALSE(sensor.read(data));
    EXPECT_TRUE(ut::logged("calibration conversion failed", 'E'));
}
