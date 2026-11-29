// components/telemetry/src/sensor_platform.cpp: remote sensor cluster over Modbus, ENABLE_HW mask from NVS.
// modbus_read_registers (components/hmodbus) is a fake behind its C++ declaration.
#include "ut_mocks.h"
#include "sensor_platform.cpp"

#include <map>

FAKE_VALUE_FUNC(esp_err_t, fake_modbus_read_registers, uint8_t, ModbusFunction, uint16_t, uint16_t, uint16_t*);
esp_err_t modbus_read_registers(uint8_t slave, ModbusFunction function, uint16_t address, uint16_t count,
                                uint16_t* out) {
    return fake_modbus_read_registers(slave, function, address, count, out);
}

namespace {

// simulated platform: register map by address, an error per request address
std::map<uint16_t, std::vector<uint16_t>> gAnswers;
std::map<uint16_t, esp_err_t> gErrors;
std::vector<uint16_t> gRequested;

esp_err_t platform(uint8_t, ModbusFunction, uint16_t address, uint16_t count, uint16_t* out) {
    gRequested.push_back(address);
    if (auto e = gErrors.find(address); e != gErrors.end()) return e->second;
    const auto& regs = gAnswers[address];
    for (uint16_t i = 0; i < count; ++i) out[i] = i < regs.size() ? regs[i] : 0;
    return ESP_OK;
}

constexpr uint32_t kPlatform = static_cast<uint32_t>(HardwareEnable::PlatformSensor);
constexpr uint32_t kSht = static_cast<uint32_t>(HardwareEnable::SensorSHT);
constexpr uint32_t kBme = static_cast<uint32_t>(HardwareEnable::SensorBME);
constexpr uint32_t kSolar = static_cast<uint32_t>(HardwareEnable::SensorSolar);

class SensorPlatformTest : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        RESET_FAKE(fake_modbus_read_registers);
        gAnswers.clear();
        gErrors.clear();
        gRequested.clear();
        fake_modbus_read_registers_fake.custom_fake = platform;
        gAnswers[HumidityTemp] = {5525, static_cast<uint16_t>(static_cast<int16_t>(-1250))};
        gAnswers[Pressure] = {10132};
        gAnswers[Solar] = {1800};
        gAnswers[Status] = {FaultBMP};
    }
    void mask(uint32_t value) { ut::nvs.setBlob<uint32_t>("enable_hardw", value); }
    SensorPlatform sensor;
    TelemetryData data{};
};

} // namespace

using SensorPlatformSmoke = SensorPlatformTest;
using SensorPlatformDeep = SensorPlatformTest;

TEST_F(SensorPlatformSmoke, AllEnabledReadsEverything) {
    mask(kPlatform | kSht | kBme | kSolar);
    ASSERT_EQ(sensor.init(), ESP_OK);
    EXPECT_TRUE(sensor.read(data));
    EXPECT_FLOAT_EQ(data.air_humidity, 55.25f);
    EXPECT_FLOAT_EQ(data.air_temperature, -12.5f);
    EXPECT_FLOAT_EQ(data.air_pressure, 101320.0f);
    EXPECT_FLOAT_EQ(data.solar_level, 1800.0f);
}

TEST_F(SensorPlatformDeep, RequestsRunFromLastToFirst) {
    mask(kPlatform | kSht | kBme | kSolar);
    ASSERT_EQ(sensor.init(), ESP_OK);
    sensor.read(data);
    EXPECT_EQ(gRequested, (std::vector<uint16_t>{Solar, Pressure, HumidityTemp}));
}

TEST_F(SensorPlatformDeep, RequestParameters) {
    mask(kPlatform | kSht);
    ASSERT_EQ(sensor.init(), ESP_OK);
    sensor.read(data);
    ASSERT_EQ(fake_modbus_read_registers_fake.call_count, 1u);
    EXPECT_EQ(fake_modbus_read_registers_fake.arg0_val, PlatformModbus::Slave);
    EXPECT_EQ(fake_modbus_read_registers_fake.arg1_val, ReadInputRegisters);
    EXPECT_EQ(fake_modbus_read_registers_fake.arg2_val, HumidityTemp);
    EXPECT_EQ(fake_modbus_read_registers_fake.arg3_val, 2);
}

TEST_F(SensorPlatformDeep, OnlyEnabledSensorsAreRequested) {
    mask(kPlatform | kSolar);
    ASSERT_EQ(sensor.init(), ESP_OK);
    data.air_pressure = 7.0f;
    EXPECT_TRUE(sensor.read(data));
    EXPECT_EQ(gRequested, (std::vector<uint16_t>{Solar}));
    EXPECT_FLOAT_EQ(data.air_pressure, 7.0f);
}

TEST_F(SensorPlatformDeep, PlatformDisabledRequestsNothing) {
    mask(kSht | kBme | kSolar);
    EXPECT_EQ(sensor.init(), ESP_OK);
    EXPECT_FALSE(sensor.read(data));
    EXPECT_EQ(fake_modbus_read_registers_fake.call_count, 0u);
    EXPECT_TRUE(ut::logged("sensor platform disabled"));
}

TEST_F(SensorPlatformDeep, PlatformEnabledWithoutSensors) {
    mask(kPlatform);
    EXPECT_EQ(sensor.init(), ESP_OK);
    EXPECT_FALSE(sensor.read(data));
    EXPECT_TRUE(ut::logged("enabled, 0 requests"));
}

TEST_F(SensorPlatformDeep, MissingMaskFails) {
    EXPECT_EQ(sensor.init(), ESP_FAIL);
    EXPECT_FALSE(sensor.read(data));
    EXPECT_TRUE(ut::logged("failed to read the hardware enable", 'E'));
}

TEST_F(SensorPlatformDeep, SixteenBitMaskOfInitFlashFails) {
    ut::nvs.setBlob<uint16_t>("enable_hardw", 0xFFFF); // init_flash stores ENABLE_HW as 2 bytes
    EXPECT_EQ(sensor.init(), ESP_FAIL);
}

// KNOWN BUG (fails until fixed): init_flash stores ENABLE_HW as 2 bytes (nvsCreateKeyBlob uint16_t),
// SensorPlatform::init reads it as uint32_t, so the read fails and the platform never starts on a fresh device.
TEST_F(SensorPlatformDeep, InitAfterInitFlashDefaultsSucceeds) {
    ASSERT_EQ(init_flash(), ESP_OK); // CONFIG_DEVICE_DEFAULT_SW_HW_ENABLE == 1: everything enabled
    EXPECT_EQ(sensor.init(), ESP_OK);
    EXPECT_TRUE(sensor.read(data));
}

TEST_F(SensorPlatformDeep, NvsOpenFailureFails) {
    mask(kPlatform | kSht);
    ut::nvs.openResult = ESP_ERR_NVS_NOT_FOUND;
    EXPECT_EQ(sensor.init(), ESP_FAIL);
}

TEST_F(SensorPlatformDeep, InitTwiceDoesNotGrowList) {
    mask(kPlatform | kSht | kBme | kSolar);
    ASSERT_EQ(sensor.init(), ESP_OK);
    ASSERT_EQ(sensor.init(), ESP_OK);
    sensor.read(data);
    EXPECT_EQ(gRequested.size(), 3u);
}

TEST_F(SensorPlatformDeep, FailedRequestAsksForFaults) {
    mask(kPlatform | kSht | kBme);
    ASSERT_EQ(sensor.init(), ESP_OK);
    gErrors[Pressure] = ESP_FAIL; // slave exception
    EXPECT_TRUE(sensor.read(data)); // humidity still read
    EXPECT_EQ(gRequested, (std::vector<uint16_t>{Pressure, Status, HumidityTemp}));
    EXPECT_TRUE(ut::logged("platform faults: 0x2", 'W'));
}

TEST_F(SensorPlatformDeep, TimeoutDoesNotAskForFaults) {
    mask(kPlatform | kSht | kBme);
    ASSERT_EQ(sensor.init(), ESP_OK);
    gErrors[Pressure] = ESP_ERR_TIMEOUT;
    gErrors[HumidityTemp] = ESP_ERR_TIMEOUT;
    EXPECT_FALSE(sensor.read(data));
    EXPECT_EQ(gRequested, (std::vector<uint16_t>{Pressure, HumidityTemp}));
}

TEST_F(SensorPlatformDeep, FaultRequestFailureNotLogged) {
    mask(kPlatform | kSolar);
    ASSERT_EQ(sensor.init(), ESP_OK);
    gErrors[Solar] = ESP_ERR_INVALID_RESPONSE;
    gErrors[Status] = ESP_ERR_TIMEOUT;
    EXPECT_FALSE(sensor.read(data));
    EXPECT_FALSE(ut::logged("platform faults"));
}
