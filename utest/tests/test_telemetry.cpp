// components/telemetry/telemetry.cpp (included: static sensors and the [[noreturn]] task).
// The sensor classes are test doubles here: their member functions forward to fff fakes.
#include <algorithm>
#include "ut_mocks.h"
#include "telemetry.cpp"

ESP_EVENT_DEFINE_BASE(COMMON_BASE_EVENTS);

// one fake per member function: <prefix>_init / _read / _online
#define SENSOR_DOUBLE(Class, Bus, prefix)                                            \
    FAKE_VALUE_FUNC(esp_err_t, prefix##_init, Bus);                                  \
    FAKE_VALUE_FUNC(bool, prefix##_read, TelemetryData*);                            \
    FAKE_VALUE_FUNC(bool, prefix##_online, Bus);                                     \
    esp_err_t Class::init(Bus bus) { return prefix##_init(bus); }                    \
    bool Class::read(TelemetryData& data) { return prefix##_read(&data); }           \
    bool Class::online(Bus bus) { return prefix##_online(bus); }

SENSOR_DOUBLE(SensorSHT4x, i2c_master_bus_handle_t, sht)
SENSOR_DOUBLE(SensorBMP5xx, i2c_master_bus_handle_t, bmp)
SENSOR_DOUBLE(SensorDS18B20, onewire_bus_handle_t, ds)
SENSOR_DOUBLE(SensorWind, adc_oneshot_unit_handle_t, wind)
SENSOR_DOUBLE(SensorXDB4xx, adc_oneshot_unit_handle_t, xdb)
SENSOR_DOUBLE(SensorBoardTemp, i2c_master_bus_handle_t, board)

FAKE_VALUE_FUNC(esp_err_t, platform_init);
FAKE_VALUE_FUNC(bool, platform_read, TelemetryData*);
esp_err_t SensorPlatform::init() { return platform_init(); }
bool SensorPlatform::read(TelemetryData& data) { return platform_read(&data); }

namespace {

i2c_master_bus_handle_t const kI2c = reinterpret_cast<i2c_master_bus_handle_t>(0x12C);

void resetSensorFakes() {
    RESET_FAKE(sht_init); RESET_FAKE(sht_read); RESET_FAKE(sht_online);
    RESET_FAKE(bmp_init); RESET_FAKE(bmp_read); RESET_FAKE(bmp_online);
    RESET_FAKE(ds_init); RESET_FAKE(ds_read); RESET_FAKE(ds_online);
    RESET_FAKE(wind_init); RESET_FAKE(wind_read); RESET_FAKE(wind_online);
    RESET_FAKE(xdb_init); RESET_FAKE(xdb_read); RESET_FAKE(xdb_online);
    RESET_FAKE(board_init); RESET_FAKE(board_read); RESET_FAKE(board_online);
    RESET_FAKE(platform_init); RESET_FAKE(platform_read);
}

void allOnline(bool online) {
    sht_online_fake.return_val = online;
    bmp_online_fake.return_val = online;
    ds_online_fake.return_val = online;
    wind_online_fake.return_val = online;
    xdb_online_fake.return_val = online;
    board_online_fake.return_val = online;
}

class TelemetryTest : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        resetSensorFakes();
        master_bus_handler = nullptr;
        adc_handle = reinterpret_cast<adc_oneshot_unit_handle_t>(0xADC);
        onewire_bus_handle = reinterpret_cast<onewire_bus_handle_t>(0x1A);
        ut::board.handles["i2c_main"] = kI2c;
    }
    // runs cbTelemetryTask for `loops` iterations
    static void runTask(unsigned loops) {
        ut::delayCallsBeforeExit = loops;
        EXPECT_THROW(cbTelemetryTask(nullptr), ut::LoopExit);
    }
};

} // namespace

using TelemetrySmoke = TelemetryTest;
using TelemetryDeep = TelemetryTest;

TEST_F(TelemetrySmoke, InitAllOnlineInitsAll) {
    allOnline(true);
    EXPECT_EQ(init_telemetry(), ESP_OK);
    EXPECT_EQ(sht_init_fake.call_count, 1u);
    EXPECT_EQ(bmp_init_fake.call_count, 1u);
    EXPECT_EQ(ds_init_fake.call_count, 1u);
    EXPECT_EQ(xdb_init_fake.call_count, 1u);
    EXPECT_EQ(wind_init_fake.call_count, 1u);
    EXPECT_EQ(board_init_fake.call_count, 1u);
    EXPECT_EQ(platform_init_fake.call_count, 1u);
}

TEST_F(TelemetrySmoke, StartCreatesTask) {
    start_telemetry();
    ASSERT_EQ(xTaskCreate_fake.call_count, 1u);
    EXPECT_EQ(xTaskCreate_fake.arg0_val, &cbTelemetryTask);
    EXPECT_STREQ(xTaskCreate_fake.arg1_val, "TelemetryTask");
    EXPECT_EQ(xTaskCreate_fake.arg2_val, 4096u);
    EXPECT_EQ(xTaskCreate_fake.arg4_val, 5u);
}

TEST_F(TelemetryDeep, InitUsesBoardBuses) {
    allOnline(true);
    init_telemetry();
    EXPECT_STREQ(esp_board_manager_get_periph_handle_fake.arg0_val, "i2c_main");
    EXPECT_EQ(sht_online_fake.arg0_val, kI2c);
    EXPECT_EQ(bmp_init_fake.arg0_val, kI2c);
    EXPECT_EQ(board_init_fake.arg0_val, kI2c);
    EXPECT_EQ(ds_init_fake.arg0_val, onewire_bus_handle);
    EXPECT_EQ(xdb_init_fake.arg0_val, adc_handle);
    EXPECT_EQ(wind_init_fake.arg0_val, adc_handle);
}

TEST_F(TelemetryDeep, InitWithoutI2cBusAborts) {
    ut::board.handles.clear();
    EXPECT_THROW(init_telemetry(), ut::EspErrorCheck);
}

TEST_F(TelemetryDeep, InitScansI2cBus) {
    init_telemetry();
    // 0x03 .. 0x77 probed by i2c_scan, plus none from the offline sensors (their online() are fakes)
    EXPECT_EQ(i2c_master_probe_fake.call_count, 0x78u - 0x03u);
    EXPECT_TRUE(ut::logged("Found device at 0x03"));
}

TEST_F(TelemetryDeep, OfflineSensorsAreNotInitialized) {
    allOnline(false);
    EXPECT_EQ(init_telemetry(), ESP_OK);
    EXPECT_EQ(sht_init_fake.call_count + bmp_init_fake.call_count + ds_init_fake.call_count +
                  xdb_init_fake.call_count + wind_init_fake.call_count + board_init_fake.call_count,
              0u);
    EXPECT_EQ(platform_init_fake.call_count, 1u); // the platform does not depend on the online mask
    EXPECT_TRUE(ut::logged("Sensor Offline: SHT41", 'E'));
    EXPECT_TRUE(ut::logged("Sensors Online:0000000"));
}

TEST_F(TelemetryDeep, OnlineMaskBits) {
    sht_online_fake.return_val = true;   // bit 0
    ds_online_fake.return_val = true;    // bit 2
    board_online_fake.return_val = true; // bit 6
    init_telemetry();
    EXPECT_TRUE(ut::logged("Sensors Online:1000101"));
    EXPECT_EQ(sht_init_fake.call_count, 1u);
    EXPECT_EQ(bmp_init_fake.call_count, 0u);
    EXPECT_EQ(ds_init_fake.call_count, 1u);
    EXPECT_EQ(board_init_fake.call_count, 1u);
}

TEST_F(TelemetryDeep, InitFailuresAreLoggedNotReturned) {
    allOnline(true);
    xdb_init_fake.return_val = ESP_ERR_NOT_SUPPORTED;
    platform_init_fake.return_val = ESP_FAIL;
    EXPECT_EQ(init_telemetry(), ESP_OK);
    EXPECT_TRUE(ut::logged("Sensor Init Failed: XDB401 (ESP_ERR_NOT_SUPPORTED)", 'E'));
    EXPECT_TRUE(ut::logged("Sensor Init Failed: Platform", 'E'));
}

TEST_F(TelemetryDeep, StartTaskFailureLogged) {
    xTaskCreate_fake.return_val = pdFAIL;
    start_telemetry();
    EXPECT_TRUE(ut::logged("Failed to create task", 'E'));
}

TEST_F(TelemetryDeep, TaskReadsAllSensorsPostsAndSleeps10s) {
    runTask(1);
    EXPECT_EQ(sht_read_fake.call_count, 1u);
    EXPECT_EQ(bmp_read_fake.call_count, 1u);
    EXPECT_EQ(xdb_read_fake.call_count, 1u);
    EXPECT_EQ(ds_read_fake.call_count, 1u);
    EXPECT_EQ(wind_read_fake.call_count, 1u);
    EXPECT_EQ(board_read_fake.call_count, 1u);
    EXPECT_EQ(platform_read_fake.call_count, 1u);
    ASSERT_EQ(ut::posted.size(), 1u);
    EXPECT_EQ(ut::posted[0].base, "COMMON_BASE_EVENTS");
    EXPECT_EQ(ut::posted[0].id, COMMON_EVENT_UPDATED_SENSOR);
    EXPECT_EQ(ut::posted[0].header.size, sizeof(TelemetryData));
    EXPECT_EQ(vTaskDelay_fake.arg0_val, pdMS_TO_TICKS(10000));
}

// KNOWN BUG (fails until fixed): esp_event_post copies event_data_size bytes from the EventData struct, but
// EventData::length() is sizeof(EventData) + payload size: the post reads past the struct.
TEST_F(TelemetryDeep, TaskPostSizeIsEventDataSize) {
    runTask(1);
    ASSERT_EQ(ut::posted.size(), 1u);
    EXPECT_EQ(ut::posted[0].size, sizeof(EventData));
}

TEST_F(TelemetryDeep, TaskPlatformReadLastSoItsValuesWin) {
    sht_read_fake.custom_fake = [](TelemetryData* d) {
        d->air_temperature = 20.0f;
        d->air_humidity = 40.0f;
        return true;
    };
    platform_read_fake.custom_fake = [](TelemetryData* d) {
        d->air_temperature = 30.0f;
        return true;
    };
    runTask(1);
    EXPECT_LT(ut::callPos(board_read), ut::callPos(platform_read));
    EXPECT_LT(ut::callPos(platform_read), ut::callPos(esp_event_post));
    EXPECT_NE(ut::callPos(esp_event_post), SIZE_MAX);
    ASSERT_EQ(ut::posted[0].payload.size(), sizeof(TelemetryData));
    TelemetryData sent{};
    std::memcpy(&sent, ut::posted[0].payload.data(), sizeof(sent));
    EXPECT_FLOAT_EQ(sent.air_temperature, 30.0f);
    EXPECT_FLOAT_EQ(sent.air_humidity, 40.0f);
}

TEST_F(TelemetryDeep, TaskKeepsLastValuesBetweenLoops) {
    static int call = 0;
    call = 0;
    wind_read_fake.custom_fake = [](TelemetryData* d) {
        if (call++ == 0) d->wind_speed = 4.5f;
        return call == 1; // second read fails and writes nothing
    };
    runTask(2);
    ASSERT_EQ(ut::posted.size(), 2u);
    TelemetryData second{};
    std::memcpy(&second, ut::posted[1].payload.data(), sizeof(second));
    EXPECT_FLOAT_EQ(second.wind_speed, 4.5f);
}
