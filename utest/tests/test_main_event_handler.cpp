// main/event_handler.cpp (included: static handler and unique name).
// mqtt_publish (components/hmqtt) and setConfiguration (components/protocol) are fakes.
#include "ut_mocks.h"
#include "event_handler.cpp"

FAKE_VALUE_FUNC(esp_err_t, fake_mqtt_publish, const char*, const char*);
esp_err_t mqtt_publish(const char* topic, const char* payload) { return fake_mqtt_publish(topic, payload); }

FAKE_VALUE_FUNC(bool, fake_setConfiguration, const char*, uint16_t);
bool setConfiguration(const char* buff, uint16_t length) { return fake_setConfiguration(buff, length); }

namespace {

std::string gTopic;
std::string gPayload;

esp_err_t publish(const char* topic, const char* payload) {
    gTopic = topic;
    gPayload = payload;
    return ESP_OK;
}

class EventHandlerTest : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        RESET_FAKE(fake_mqtt_publish);
        RESET_FAKE(fake_setConfiguration);
        uniqueName.fill(0);
        gTopic.clear();
        gPayload.clear();
        fake_mqtt_publish_fake.custom_fake = publish;
    }
    static void sensorEvent(TelemetryData& t) {
        EventData event{sizeof(TelemetryData), &t};
        cbCommonEventHandler(nullptr, COMMON_BASE_EVENTS, COMMON_EVENT_UPDATED_SENSOR, &event);
    }
    // the record after the timestamp field
    static std::string afterTimestamp(const std::string& record) { return record.substr(record.find('|') + 1); }
};

} // namespace

using MainEventHandlerSmoke = EventHandlerTest;
using MainEventHandlerDeep = EventHandlerTest;

TEST_F(MainEventHandlerSmoke, InitRegistersOnCommonBase) {
    init_event_app_handle();
    ASSERT_EQ(esp_event_handler_instance_register_fake.call_count, 1u);
    EXPECT_EQ(esp_event_handler_instance_register_fake.arg0_val, COMMON_BASE_EVENTS);
    EXPECT_EQ(esp_event_handler_instance_register_fake.arg1_val, ESP_EVENT_ANY_ID);
    EXPECT_EQ(esp_event_handler_instance_register_fake.arg2_val, &cbCommonEventHandler);
}

TEST_F(MainEventHandlerSmoke, SensorEventPublishesTelemetry) {
    ut::nvs.strings["device_unique"] = "station-7";
    init_event_app_handle();
    TelemetryData t{21.04f, 55.55f, 101325.0f, 0.3f, 18.25f, 1800.0f, 4.44f, 36.96f};
    sensorEvent(t);
    EXPECT_EQ(gTopic, "/client/telemetry");
    // order: name, air temp, humidity, pressure, soil temp, wind, solar, board temp (water pressure not sent)
    EXPECT_EQ(afterTimestamp(gPayload), "station-7|21.0|55.5|101325.0|18.2|4.4|1800.0|37.0");
}

TEST_F(MainEventHandlerDeep, TimestampIsHexUnixTime) {
    init_event_app_handle();
    TelemetryData t{};
    const time_t before = time(nullptr);
    sensorEvent(t);
    const time_t after = time(nullptr);
    ASSERT_EQ(gPayload.rfind("0x", 0), 0u);
    const auto stamp = static_cast<time_t>(std::stoull(gPayload.substr(2, gPayload.find('|') - 2), nullptr, 16));
    EXPECT_GE(stamp, before);
    EXPECT_LE(stamp, after);
}

TEST_F(MainEventHandlerDeep, MissingUniqueNameIsNA) {
    init_event_app_handle();
    TelemetryData t{};
    sensorEvent(t);
    EXPECT_EQ(afterTimestamp(gPayload), "<NA>|0.0|0.0|0.0|0.0|0.0|0.0|0.0");
}

TEST_F(MainEventHandlerDeep, EmptyUniqueNameIsNA) {
    ut::nvs.strings["device_unique"] = "";
    init_event_app_handle();
    EXPECT_STREQ(uniqueName.data(), "<NA>");
}

TEST_F(MainEventHandlerDeep, UniqueNameUpTo32Characters) {
    ut::nvs.strings["device_unique"] = std::string(32, 'n');
    init_event_app_handle();
    EXPECT_EQ(std::string(uniqueName.data()), std::string(32, 'n'));
}

TEST_F(MainEventHandlerDeep, TooLongUniqueNameIsNA) {
    ut::nvs.strings["device_unique"] = std::string(33, 'n'); // does not fit uniqueName (33 with NUL)
    init_event_app_handle();
    EXPECT_STREQ(uniqueName.data(), "<NA>");
}

TEST_F(MainEventHandlerDeep, ConfigurationEventStoresConfiguration) {
    fake_setConfiguration_fake.return_val = true;
    char payload[] = "\x01\x00\x00\x01";
    EventData event{4, payload};
    cbCommonEventHandler(nullptr, COMMON_BASE_EVENTS, COMMON_EVENT_ACCEPT_SERVER_CONFIGURATION, &event);
    ASSERT_EQ(fake_setConfiguration_fake.call_count, 1u);
    EXPECT_EQ(fake_setConfiguration_fake.arg0_val, payload);
    EXPECT_EQ(fake_setConfiguration_fake.arg1_val, 4u);
    EXPECT_FALSE(ut::logged("Failed to set configuration"));
}

TEST_F(MainEventHandlerDeep, ConfigurationFailureLogged) {
    char payload[4] = {};
    EventData event{4, payload};
    cbCommonEventHandler(nullptr, COMMON_BASE_EVENTS, COMMON_EVENT_ACCEPT_SERVER_CONFIGURATION, &event);
    EXPECT_TRUE(ut::logged("Failed to set configuration", 'E'));
}

TEST_F(MainEventHandlerDeep, PowerEventAndOtherBasesIgnored) {
    PowerStatus power{};
    EventData event{sizeof(power), &power};
    cbCommonEventHandler(nullptr, COMMON_BASE_EVENTS, COMMON_EVENT_UPDATED_POWER, &event);
    const char* otherBase = "OTHER_BASE";
    cbCommonEventHandler(nullptr, otherBase, COMMON_EVENT_UPDATED_SENSOR, &event);
    EXPECT_EQ(fake_mqtt_publish_fake.call_count, 0u);
    EXPECT_EQ(fake_setConfiguration_fake.call_count, 0u);
}
