// main/entrypoint.cpp (included: app_main, init_gpio/init_adc, the SNTP callback).
// init_flash/NvsConfig are the real ones (ut_flash_src); every other component is a fake.
#include <algorithm>
#include <cstdlib>
#include "ut_mocks.h"
#include "onewire_mocks.h"
#include "entrypoint.cpp"

// defined by telemetry.cpp in the firmware
adc_oneshot_unit_handle_t adc_handle = nullptr;
onewire_bus_handle_t onewire_bus_handle = nullptr;

FAKE_VOID_FUNC(fake_init_wifi_softap);
FAKE_VOID_FUNC(fake_start_wifi);
FAKE_VOID_FUNC(fake_init_wifi_sta);
FAKE_VALUE_FUNC(esp_err_t, fake_init_telemetry);
FAKE_VOID_FUNC(fake_start_telemetry);
FAKE_VOID_FUNC(fake_init_event_app_handle);
FAKE_VALUE_FUNC(esp_err_t, fake_init_sntp, const char*, timer_cb);
FAKE_VALUE_FUNC(esp_err_t, fake_start_sntp);
FAKE_VOID_FUNC(fake_init_hmqtt);
FAKE_VOID_FUNC(fake_start_hmqtt);
FAKE_VALUE_FUNC(esp_err_t, fake_init_modbus);

void init_wifi_softap() { fake_init_wifi_softap(); }
void start_wifi() { fake_start_wifi(); }
void init_wifi_sta() { fake_init_wifi_sta(); }
void* start_webserver() { return nullptr; }
esp_err_t init_telemetry() { return fake_init_telemetry(); }
void start_telemetry() { fake_start_telemetry(); }
void init_event_app_handle() { fake_init_event_app_handle(); }
esp_err_t init_sntp(const char* server, timer_cb cb) { return fake_init_sntp(server, cb); }
esp_err_t start_sntp() { return fake_start_sntp(); }
void init_hmqtt() { fake_init_hmqtt(); }
void start_hmqtt() { fake_start_hmqtt(); }
esp_err_t init_modbus() { return fake_init_modbus(); }

namespace {

periph_gpio_handle_t gValves[CONFIG_DEVICE_MAX_VALVES];
periph_gpio_handle_t gOneWire{GPIO_NUM_4};
periph_gpio_handle_t gConfigMode{GPIO_NUM_23};
periph_adc_handle_t gAdc;
onewire_bus_handle_t const kOneWireBus = reinterpret_cast<onewire_bus_handle_t>(0x1A);
std::string gSntpServer;
onewire_bus_config_t gBusConfig;
onewire_bus_rmt_config_t gRmtConfig;

esp_err_t newBus(const onewire_bus_config_t* bus, const onewire_bus_rmt_config_t* rmt, onewire_bus_handle_t* out) {
    gBusConfig = *bus;
    gRmtConfig = *rmt;
    *out = kOneWireBus;
    return ESP_OK;
}

esp_err_t sntpInit(const char* server, timer_cb) {
    gSntpServer = server; // a stack buffer of app_main
    return ESP_OK;
}

class EntrypointTest : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        ut::resetOnewireMocks();
        RESET_FAKE(fake_init_wifi_softap);
        RESET_FAKE(fake_start_wifi);
        RESET_FAKE(fake_init_wifi_sta);
        RESET_FAKE(fake_init_telemetry);
        RESET_FAKE(fake_start_telemetry);
        RESET_FAKE(fake_init_event_app_handle);
        RESET_FAKE(fake_init_sntp);
        RESET_FAKE(fake_start_sntp);
        RESET_FAKE(fake_init_hmqtt);
        RESET_FAKE(fake_start_hmqtt);
        RESET_FAKE(fake_init_modbus);
        FFF_RESET_HISTORY();
        adc_handle = nullptr;
        onewire_bus_handle = nullptr;
        valve_gpio_pins.fill(GPIO_NUM_NC);
        gSntpServer.clear();
        gBusConfig = {};
        gRmtConfig = {};
        for (int i = 0; i < CONFIG_DEVICE_MAX_VALVES; ++i) {
            gValves[i].gpio_num = static_cast<gpio_num_t>(GPIO_NUM_10 + i);
            ut::board.handles["gpio_valve_" + std::to_string(i)] = &gValves[i];
        }
        ut::board.handles["gpio_onewire"] = &gOneWire;
        ut::board.handles["gpio_config_mode"] = &gConfigMode;
        gAdc.oneshot = reinterpret_cast<adc_oneshot_unit_handle_t>(0xADC);
        ut::board.handles["adc_pressure"] = &gAdc;
        onewire_new_bus_rmt_fake.custom_fake = newBus;
        fake_init_sntp_fake.custom_fake = sntpInit;
        gpio_get_level_fake.return_val = 1; // config-mode switch released
        ut::nvs.strings["wifi_ssid"] = "HomeNet";
        ut::nvs.strings["ntp_server"] = "pool.ntp.org";
    }
};

} // namespace

using MainEntrypointSmoke = EntrypointTest;
using MainEntrypointDeep = EntrypointTest;

TEST_F(MainEntrypointSmoke, RegularBootStartsServices) {
    app_main();
    EXPECT_EQ(fake_init_telemetry_fake.call_count, 1u);
    EXPECT_EQ(fake_init_wifi_sta_fake.call_count, 1u);
    EXPECT_EQ(fake_start_wifi_fake.call_count, 1u);
    EXPECT_EQ(fake_init_hmqtt_fake.call_count, 1u);
    EXPECT_EQ(fake_start_telemetry_fake.call_count, 1u);
    EXPECT_EQ(fake_init_wifi_softap_fake.call_count, 0u);
}

TEST_F(MainEntrypointSmoke, ConfigSwitchStartsSoftAp) {
    gpio_get_level_fake.return_val = 0;
    app_main();
    EXPECT_EQ(fake_init_wifi_softap_fake.call_count, 1u);
    EXPECT_EQ(fake_start_wifi_fake.call_count, 1u);
    EXPECT_EQ(fake_init_telemetry_fake.call_count, 0u);
}

TEST_F(MainEntrypointDeep, BootPreparesBoardFlashAndEventLoop) {
    app_main();
    EXPECT_EQ(esp_board_manager_init_fake.call_count, 1u);
    EXPECT_EQ(nvs_flash_init_fake.call_count, 1u);
    EXPECT_EQ(esp_event_loop_create_default_fake.call_count, 1u);
    EXPECT_EQ(gpio_get_level_fake.arg0_val, GPIO_NUM_23);
}

TEST_F(MainEntrypointDeep, ValvePinsFromBoardManager) {
    app_main();
    for (int i = 0; i < CONFIG_DEVICE_MAX_VALVES; ++i) {
        EXPECT_EQ(valve_gpio_pins[i], static_cast<gpio_num_t>(GPIO_NUM_10 + i)) << i;
    }
}

TEST_F(MainEntrypointDeep, MissingValvePinAborts) {
    ut::board.handles.erase("gpio_valve_7");
    EXPECT_THROW(app_main(), ut::EspErrorCheck);
}

TEST_F(MainEntrypointDeep, OneWireBusOnBoardPinWithPullUp) {
    app_main();
    EXPECT_EQ(gBusConfig.bus_gpio_num, GPIO_NUM_4);
    EXPECT_TRUE(gBusConfig.flags.en_pull_up);
    EXPECT_EQ(gRmtConfig.max_rx_bytes, 10u);
    EXPECT_EQ(onewire_bus_handle, kOneWireBus);
}

TEST_F(MainEntrypointDeep, OneWireFailureAborts) {
    onewire_new_bus_rmt_fake.custom_fake = nullptr;
    onewire_new_bus_rmt_fake.return_val = ESP_ERR_NO_MEM;
    EXPECT_THROW(app_main(), ut::EspErrorCheck);
}

TEST_F(MainEntrypointDeep, AdcHandleFromBoardManager) {
    app_main();
    EXPECT_EQ(adc_handle, gAdc.oneshot);
}

TEST_F(MainEntrypointDeep, FlashFailureAborts) {
    nvs_flash_init_fake.return_val = ESP_ERR_NVS_NO_FREE_PAGES;
    nvs_flash_erase_fake.return_val = ESP_FAIL; // init_flash returns this error
    EXPECT_THROW(app_main(), ut::EspErrorCheck);
    EXPECT_EQ(esp_event_loop_create_default_fake.call_count, 0u);
}

TEST_F(MainEntrypointDeep, EmptySsidStartsSoftAp) {
    ut::nvs.strings.erase("wifi_ssid"); // init_flash creates it empty
    app_main();
    EXPECT_EQ(fake_init_wifi_softap_fake.call_count, 1u);
    EXPECT_EQ(fake_init_telemetry_fake.call_count, 0u);
    EXPECT_EQ(fake_init_hmqtt_fake.call_count, 0u);
}

TEST_F(MainEntrypointDeep, RegularBootOrder) {
    app_main();
    EXPECT_LT(ut::callPos(fake_init_telemetry), ut::callPos(fake_init_event_app_handle));
    EXPECT_LT(ut::callPos(fake_init_event_app_handle), ut::callPos(fake_init_wifi_sta));
    EXPECT_LT(ut::callPos(fake_init_wifi_sta), ut::callPos(fake_start_wifi));
    EXPECT_LT(ut::callPos(fake_start_wifi), ut::callPos(fake_init_sntp));
    EXPECT_LT(ut::callPos(fake_init_sntp), ut::callPos(fake_init_hmqtt));
    EXPECT_LT(ut::callPos(fake_init_hmqtt), ut::callPos(fake_init_modbus));
    EXPECT_LT(ut::callPos(fake_init_modbus), ut::callPos(fake_start_sntp));
    EXPECT_LT(ut::callPos(fake_start_sntp), ut::callPos(fake_start_telemetry));
    EXPECT_NE(ut::callPos(fake_start_telemetry), SIZE_MAX);
    EXPECT_EQ(fake_start_hmqtt_fake.call_count, 0u); // MQTT starts only after the time sync
}

TEST_F(MainEntrypointDeep, SntpGetsServerAndTimeSyncCallback) {
    app_main();
    EXPECT_EQ(gSntpServer, "pool.ntp.org");
    EXPECT_EQ(fake_init_sntp_fake.arg1_val, &continue_after_time_sync_cb);
}

TEST_F(MainEntrypointDeep, ModbusFailureIsLoggedAndBootContinues) {
    fake_init_modbus_fake.return_val = ESP_FAIL;
    app_main();
    EXPECT_TRUE(ut::logged("RS-485 init failed", 'E'));
    EXPECT_EQ(fake_start_telemetry_fake.call_count, 1u);
}

TEST_F(MainEntrypointDeep, TelemetryFailureStopsRegularBoot) {
    fake_init_telemetry_fake.return_val = ESP_FAIL;
    app_main();
    EXPECT_EQ(fake_init_wifi_sta_fake.call_count, 0u);
    EXPECT_EQ(fake_start_wifi_fake.call_count, 0u);
    EXPECT_EQ(fake_init_hmqtt_fake.call_count, 0u);
    EXPECT_TRUE(ut::logged("working stage"));
}

TEST_F(MainEntrypointDeep, SoftApModeLogsFreeHeap) {
    gpio_get_level_fake.return_val = 0;
    esp_get_free_heap_size_fake.return_val = 200 * 1024;
    app_main();
    EXPECT_TRUE(ut::logged("free heap: 200K"));
}

TEST_F(MainEntrypointDeep, TimeSyncSetsTimezoneAndStartsMqtt) {
    ut::nvs.strings["locale_tz"] = "IST-2IDT,M3.4.4/26,M10.5.0";
    continue_after_time_sync_cb(nullptr);
    EXPECT_STREQ(getenv("TZ"), "IST-2IDT,M3.4.4/26,M10.5.0");
    EXPECT_EQ(fake_start_hmqtt_fake.call_count, 1u);
}

TEST_F(MainEntrypointDeep, TimeSyncWithoutTimezoneDoesNotStartMqtt) {
    continue_after_time_sync_cb(nullptr);
    EXPECT_EQ(fake_start_hmqtt_fake.call_count, 0u);
    EXPECT_TRUE(ut::logged("failed to set timezone", 'E'));
}
