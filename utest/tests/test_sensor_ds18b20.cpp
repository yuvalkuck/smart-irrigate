// components/telemetry/src/sensor_ds18b20.cpp (included: static device handle).
#include "ut_mocks.h"
#include "onewire_mocks.h"
#include "ds18b20_mocks.h"
#include "sensor_ds18b20.cpp"

// defined by telemetry.cpp in the firmware
onewire_bus_handle_t onewire_bus_handle = nullptr;

namespace {

onewire_bus_handle_t const kBus = reinterpret_cast<onewire_bus_handle_t>(0x1A);
ds18b20_device_handle_t const kDs = reinterpret_cast<ds18b20_device_handle_t>(0xD5);

// ROM search simulation: one scan is a list of (result, address) answers of onewire_device_iter_get_next
std::vector<std::vector<std::pair<esp_err_t, uint64_t>>> gScans;
size_t gScan = 0;
size_t gStep = 0;

esp_err_t newIter(onewire_bus_handle_t, onewire_device_iter_handle_t* it) {
    *it = reinterpret_cast<onewire_device_iter_handle_t>(0x17);
    gStep = 0;
    return ESP_OK;
}

esp_err_t delIter(onewire_device_iter_handle_t) {
    ++gScan;
    return ESP_OK;
}

esp_err_t nextDevice(onewire_device_iter_handle_t, onewire_device_t* dev) {
    if (gScan >= gScans.size() || gStep >= gScans[gScan].size()) return ESP_ERR_NOT_FOUND;
    const auto [rc, address] = gScans[gScan][gStep++];
    dev->address = address;
    return rc;
}

esp_err_t newDevice(onewire_bus_handle_t, const ds18b20_config_t*, ds18b20_device_handle_t* out) {
    *out = kDs;
    return ESP_OK;
}

class SensorDs18b20Test : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        ut::resetOnewireMocks();
        ut::resetDs18b20Mocks();
        dev_handle = nullptr;
        gScans.clear();
        gScan = 0;
        gStep = 0;
        onewire_new_device_iter_fake.custom_fake = newIter;
        onewire_del_device_iter_fake.custom_fake = delIter;
        onewire_device_iter_get_next_fake.custom_fake = nextDevice;
        ds18b20_new_device_from_bus_fake.custom_fake = newDevice;
    }
    SensorDS18B20 sensor;
    TelemetryData data{};
};

} // namespace

using SensorDs18b20Smoke = SensorDs18b20Test;
using SensorDs18b20Deep = SensorDs18b20Test;

TEST_F(SensorDs18b20Smoke, InitThenReadSoilTemperature) {
    gScans = {{{ESP_OK, 0xAA00000000000028ull}}};
    ASSERT_EQ(sensor.init(kBus), ESP_OK);
    ds18b20_get_temperature_fake.custom_fake = [](ds18b20_device_handle_t, float* t) -> esp_err_t {
        *t = 18.75f;
        return ESP_OK;
    };
    EXPECT_TRUE(sensor.read(data));
    EXPECT_FLOAT_EQ(data.soile_temperature, 18.75f);
}

TEST_F(SensorDs18b20Deep, OnlineOnPresencePulse) {
    EXPECT_TRUE(sensor.online(kBus));
    EXPECT_EQ(onewire_bus_reset_fake.arg0_val, kBus);
}

TEST_F(SensorDs18b20Deep, OfflineWithoutPresence) {
    onewire_bus_reset_fake.return_val = ESP_ERR_NOT_FOUND;
    EXPECT_FALSE(sensor.online(kBus));
    EXPECT_TRUE(ut::logged("no presence pulse", 'W'));
}

TEST_F(SensorDs18b20Deep, OfflineOnBusError) {
    onewire_bus_reset_fake.return_val = ESP_FAIL;
    EXPECT_FALSE(sensor.online(kBus));
    EXPECT_TRUE(ut::logged("onewire_bus_reset() error", 'E'));
}

TEST_F(SensorDs18b20Deep, InitSkipsOtherFamilies) {
    gScans = {{{ESP_OK, 0x0000000000000010ull}, {ESP_OK, 0x0000000000000028ull}}};
    ASSERT_EQ(sensor.init(kBus), ESP_OK);
    EXPECT_EQ(onewire_new_device_iter_fake.call_count, 1u);
    EXPECT_EQ(ds18b20_set_resolution_fake.arg0_val, kDs);
    EXPECT_EQ(ds18b20_set_resolution_fake.arg1_val, DS18B20_RESOLUTION_12B);
}

TEST_F(SensorDs18b20Deep, InitRetriesAfterCrcError) {
    gScans = {{{ESP_ERR_INVALID_CRC, 0}}, {{ESP_OK, 0x28}}};
    ASSERT_EQ(sensor.init(kBus), ESP_OK);
    EXPECT_EQ(onewire_new_device_iter_fake.call_count, 2u);
    EXPECT_TRUE(ut::logged("ROM search CRC error (attempt 1/5)", 'W'));
}

TEST_F(SensorDs18b20Deep, InitGivesUpAfterFiveScans) {
    EXPECT_EQ(sensor.init(kBus), ESP_ERR_NOT_FOUND);
    EXPECT_EQ(onewire_new_device_iter_fake.call_count, 5u);
    EXPECT_EQ(onewire_del_device_iter_fake.call_count, 5u);
    EXPECT_EQ(ds18b20_new_device_from_bus_fake.call_count, 0u);
    EXPECT_FALSE(sensor.read(data));
}

TEST_F(SensorDs18b20Deep, InitIterFailureAborts) {
    onewire_new_device_iter_fake.custom_fake = nullptr;
    onewire_new_device_iter_fake.return_val = ESP_ERR_NO_MEM;
    EXPECT_THROW(sensor.init(kBus), ut::EspErrorCheck);
}

TEST_F(SensorDs18b20Deep, InitNewDeviceFailure) {
    gScans = {{{ESP_OK, 0x28}}};
    ds18b20_new_device_from_bus_fake.custom_fake = nullptr;
    ds18b20_new_device_from_bus_fake.return_val = ESP_ERR_NO_MEM;
    EXPECT_EQ(sensor.init(kBus), ESP_ERR_NO_MEM);
    EXPECT_FALSE(sensor.read(data));
}

TEST_F(SensorDs18b20Deep, ReadBeforeInitIsFalse) {
    EXPECT_FALSE(sensor.read(data));
    EXPECT_EQ(ds18b20_trigger_temperature_conversion_fake.call_count, 0u);
}

TEST_F(SensorDs18b20Deep, ReadTriggerFailure) {
    gScans = {{{ESP_OK, 0x28}}};
    ASSERT_EQ(sensor.init(kBus), ESP_OK);
    ds18b20_trigger_temperature_conversion_fake.return_val = ESP_ERR_TIMEOUT;
    EXPECT_FALSE(sensor.read(data));
    EXPECT_EQ(ds18b20_get_temperature_fake.call_count, 0u);
}

TEST_F(SensorDs18b20Deep, ReadTemperatureFailure) {
    gScans = {{{ESP_OK, 0x28}}};
    ASSERT_EQ(sensor.init(kBus), ESP_OK);
    ds18b20_get_temperature_fake.return_val = ESP_ERR_INVALID_CRC;
    EXPECT_FALSE(sensor.read(data));
    EXPECT_EQ(ds18b20_trigger_temperature_conversion_fake.arg0_val, kDs);
}
