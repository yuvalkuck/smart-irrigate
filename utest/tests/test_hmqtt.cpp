// components/hmqtt: the .cpp is included to reach mqttEventHandler and reset its static state.
#include "ut_mocks.h"
#include "mqtt_mocks.h"
#include "hmqtt.cpp"

// the certificates EMBED_TXTFILES links into the firmware (declared extern with asm labels in hmqtt.cpp)
const uint8_t ca_crt_start[] = "CA-CERT";
const uint8_t client_crt_start[] = "CLIENT-CERT";
const uint8_t client_key_start[] = "CLIENT-KEY";

ESP_EVENT_DEFINE_BASE(COMMON_BASE_EVENTS);

namespace {

esp_mqtt_client_handle_t const kClient = reinterpret_cast<esp_mqtt_client_handle_t>(0xC11E);
esp_mqtt_client_config_t gConfig;

esp_mqtt_client_handle_t clientInit(const esp_mqtt_client_config_t* cfg) {
    gConfig = *cfg;
    return kClient;
}

class HmqttTest : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        ut::resetMqttMocks();
        std::memset(mqtt_broker_uri, 0, sizeof(mqtt_broker_uri));
        std::memset(mqtt_username, 0, sizeof(mqtt_username));
        std::memset(mqtt_password, 0, sizeof(mqtt_password));
        mqtt_cfg = {};
        hClient = nullptr;
        reassembly_buffer.clear();
        total_expected_data = 0;
        gConfig = {};
        ut::nvs.strings["mqtt_url"] = "mqtts://broker:8883";
        ut::nvs.strings["mqtt_uname"] = "user";
        ut::nvs.strings["mqtt_pword"] = "pass";
        esp_mqtt_client_init_fake.custom_fake = clientInit;
    }

    // feeds one MQTT_EVENT_DATA chunk to the handler
    static void dataChunk(const char* topic, const std::string& chunk, int offset, int total) {
        esp_mqtt_event_t event{};
        event.event_id = MQTT_EVENT_DATA;
        std::string topicCopy = topic ? topic : "";
        std::string data = chunk;
        event.topic = offset == 0 ? topicCopy.data() : nullptr;
        event.topic_len = offset == 0 ? static_cast<int>(topicCopy.size()) : 0;
        event.data = data.data();
        event.data_len = static_cast<int>(data.size());
        event.current_data_offset = offset;
        event.total_data_len = total;
        mqttEventHandler(nullptr, "MQTT_EVENTS", MQTT_EVENT_DATA, &event);
    }
};

} // namespace

using HmqttSmoke = HmqttTest;
using HmqttDeep = HmqttTest;

TEST_F(HmqttSmoke, InitCreatesClientAndRegistersHandler) {
    init_hmqtt();
    EXPECT_EQ(esp_mqtt_client_init_fake.call_count, 1u);
    ASSERT_EQ(esp_mqtt_client_register_event_fake.call_count, 1u);
    EXPECT_EQ(esp_mqtt_client_register_event_fake.arg0_val, kClient);
    EXPECT_EQ(esp_mqtt_client_register_event_fake.arg1_val, MQTT_EVENT_ANY);
    EXPECT_EQ(esp_mqtt_client_register_event_fake.arg2_val, &mqttEventHandler);
}

TEST_F(HmqttSmoke, PublishSendsQos1) {
    init_hmqtt();
    esp_mqtt_client_publish_fake.return_val = 5;
    EXPECT_EQ(mqtt_publish("/client/telemetry", "a|b"), 5);
    EXPECT_EQ(esp_mqtt_client_publish_fake.arg0_val, kClient);
    EXPECT_STREQ(esp_mqtt_client_publish_fake.arg1_val, "/client/telemetry");
    EXPECT_STREQ(esp_mqtt_client_publish_fake.arg2_val, "a|b");
    EXPECT_EQ(esp_mqtt_client_publish_fake.arg3_val, 3);
    EXPECT_EQ(esp_mqtt_client_publish_fake.arg4_val, 1);
    EXPECT_EQ(esp_mqtt_client_publish_fake.arg5_val, 0);
}

TEST_F(HmqttDeep, InitConfigFromNvsAndCertificates) {
    init_hmqtt();
    EXPECT_STREQ(gConfig.broker.address.uri, "mqtts://broker:8883");
    EXPECT_STREQ(gConfig.credentials.username, "user");
    EXPECT_STREQ(gConfig.credentials.authentication.password, "pass");
    EXPECT_STREQ(gConfig.broker.verification.certificate, "CA-CERT");
    EXPECT_STREQ(gConfig.credentials.authentication.certificate, "CLIENT-CERT");
    EXPECT_STREQ(gConfig.credentials.authentication.key, "CLIENT-KEY");
    EXPECT_TRUE(gConfig.broker.verification.skip_cert_common_name_check);
}

TEST_F(HmqttDeep, InitStopsWithoutUrl) {
    ut::nvs.strings.erase("mqtt_url");
    init_hmqtt();
    EXPECT_EQ(esp_mqtt_client_init_fake.call_count, 0u);
    EXPECT_TRUE(ut::logged("Failed to get MQTT URL", 'E'));
}

TEST_F(HmqttDeep, InitStopsWithoutUsername) {
    ut::nvs.strings.erase("mqtt_uname");
    init_hmqtt();
    EXPECT_EQ(esp_mqtt_client_init_fake.call_count, 0u);
    EXPECT_TRUE(ut::logged("Failed to get MQTT Username", 'E'));
}

TEST_F(HmqttDeep, InitStopsWithoutPassword) {
    ut::nvs.strings.erase("mqtt_pword");
    init_hmqtt();
    EXPECT_EQ(esp_mqtt_client_init_fake.call_count, 0u);
    EXPECT_TRUE(ut::logged("Failed to get MQTT Password", 'E'));
}

TEST_F(HmqttDeep, InitStopsWhenUrlTooLong) {
    ut::nvs.strings["mqtt_url"] = std::string(300, 'u'); // mqtt_broker_uri holds 256
    init_hmqtt();
    EXPECT_EQ(esp_mqtt_client_init_fake.call_count, 0u);
}

TEST_F(HmqttDeep, InitClientFailureDoesNotRegister) {
    esp_mqtt_client_init_fake.custom_fake = nullptr; // returns nullptr
    init_hmqtt();
    EXPECT_EQ(esp_mqtt_client_register_event_fake.call_count, 0u);
    EXPECT_TRUE(ut::logged("esp_mqtt_client_init failed", 'E'));
}

TEST_F(HmqttDeep, StartStartsClient) {
    init_hmqtt();
    start_hmqtt();
    EXPECT_EQ(esp_mqtt_client_start_fake.call_count, 1u);
    EXPECT_EQ(esp_mqtt_client_start_fake.arg0_val, kClient);
}

TEST_F(HmqttDeep, ConnectedSubscribesToConfiguration) {
    init_hmqtt();
    esp_mqtt_event_t event{};
    event.event_id = MQTT_EVENT_CONNECTED;
    mqttEventHandler(nullptr, "MQTT_EVENTS", MQTT_EVENT_CONNECTED, &event);
    ASSERT_EQ(esp_mqtt_client_subscribe_single_fake.call_count, 1u);
    EXPECT_EQ(esp_mqtt_client_subscribe_single_fake.arg0_val, kClient);
    EXPECT_STREQ(esp_mqtt_client_subscribe_single_fake.arg1_val, "/client/configuration");
    EXPECT_EQ(esp_mqtt_client_subscribe_single_fake.arg2_val, 0);
}

TEST_F(HmqttDeep, OtherEventsOnlyLog) {
    for (auto id : {MQTT_EVENT_DISCONNECTED, MQTT_EVENT_SUBSCRIBED, MQTT_EVENT_UNSUBSCRIBED, MQTT_EVENT_PUBLISHED,
                    MQTT_EVENT_BEFORE_CONNECT}) {
        esp_mqtt_event_t event{};
        event.event_id = id;
        mqttEventHandler(nullptr, "MQTT_EVENTS", id, &event);
    }
    EXPECT_EQ(esp_mqtt_client_subscribe_single_fake.call_count, 0u);
    EXPECT_TRUE(ut::posted.empty());
    EXPECT_TRUE(ut::logged("MQTT_EVENT_DISCONNECTED"));
    EXPECT_TRUE(ut::logged("Other event id"));
}

TEST_F(HmqttDeep, ErrorEventTcpTransportLogsErrors) {
    esp_mqtt_error_codes_t codes{};
    codes.error_type = MQTT_ERROR_TYPE_TCP_TRANSPORT;
    codes.esp_tls_last_esp_err = 0x8001;
    codes.esp_transport_sock_errno = 104;
    esp_mqtt_event_t event{};
    event.event_id = MQTT_EVENT_ERROR;
    event.error_handle = &codes;
    mqttEventHandler(nullptr, "MQTT_EVENTS", MQTT_EVENT_ERROR, &event);
    EXPECT_TRUE(ut::logged("reported from esp-tls: 0x8001", 'E'));
    EXPECT_TRUE(ut::logged("captured as transport's socket errno: 0x68", 'E'));
    EXPECT_FALSE(ut::logged("tls stack", 'E')); // zero codes are not logged
}

TEST_F(HmqttDeep, SingleChunkConfigurationIsPosted) {
    dataChunk("/client/configuration", "ABCDEF", 0, 6);
    ASSERT_EQ(ut::posted.size(), 1u);
    EXPECT_EQ(ut::posted[0].base, "COMMON_BASE_EVENTS");
    EXPECT_EQ(ut::posted[0].id, COMMON_EVENT_ACCEPT_SERVER_CONFIGURATION);
    EXPECT_EQ(ut::posted[0].header.size, 6u);
    EXPECT_EQ(std::string(ut::posted[0].payload.begin(), ut::posted[0].payload.end()), "ABCDEF");
    EXPECT_EQ(esp_event_post_fake.arg4_val, portMAX_DELAY);
}

TEST_F(HmqttDeep, ChunksAreReassembled) {
    dataChunk("/client/configuration", "0123", 0, 10);
    EXPECT_TRUE(ut::posted.empty());
    // later chunks carry no topic; the code keeps the event->topic of the last chunk
    std::string topic = "/client/configuration";
    esp_mqtt_event_t event{};
    std::string data = "456789";
    event.topic = topic.data();
    event.topic_len = static_cast<int>(topic.size());
    event.data = data.data();
    event.data_len = 6;
    event.current_data_offset = 4;
    event.total_data_len = 10;
    mqttEventHandler(nullptr, "MQTT_EVENTS", MQTT_EVENT_DATA, &event);
    ASSERT_EQ(ut::posted.size(), 1u);
    EXPECT_EQ(std::string(ut::posted[0].payload.begin(), ut::posted[0].payload.end()), "0123456789");
}

// KNOWN BUG (fails until fixed): esp_event_post copies event_data_size bytes from the EventData struct, but
// EventData::length() is sizeof(EventData) + payload size: the post reads past the struct. The payload is
// behind EventData::data, so the size is sizeof(EventData).
TEST_F(HmqttDeep, ConfigurationEventPostSizeIsEventDataSize) {
    dataChunk("/client/configuration", "ABCDEF", 0, 6);
    ASSERT_EQ(ut::posted.size(), 1u);
    EXPECT_EQ(ut::posted[0].size, sizeof(EventData));
}

// KNOWN BUG (fails until fixed): only the first chunk of a message has a topic (later chunks: topic nullptr,
// topic_len 0), but the topic is compared when the last chunk arrives: strncmp(nullptr, ..., 0) is 0, so the
// last chunk of ANY multi-chunk message is taken as a configuration.
TEST_F(HmqttDeep, MultiChunkMessageOfOtherTopicIsNotPosted) {
    dataChunk("/client/other", "0123", 0, 10);
    dataChunk(nullptr, "456789", 4, 10);
    EXPECT_TRUE(ut::posted.empty());
}

TEST_F(HmqttDeep, MultiChunkConfigurationIsPostedWhenLaterChunksHaveNoTopic) {
    dataChunk("/client/configuration", "0123", 0, 10);
    dataChunk(nullptr, "456789", 4, 10);
    ASSERT_EQ(ut::posted.size(), 1u);
}

TEST_F(HmqttDeep, OtherTopicIsNotPosted) {
    dataChunk("/client/other", "XYZ", 0, 3);
    EXPECT_TRUE(ut::posted.empty());
    EXPECT_TRUE(ut::logged("fully reassembled"));
}

TEST_F(HmqttDeep, TooLargeMessageIsDropped) {
    dataChunk("/client/configuration", std::string(10, 'x'), 0, 4097);
    EXPECT_TRUE(ut::posted.empty());
    EXPECT_TRUE(ut::logged("too large", 'E'));
    EXPECT_EQ(total_expected_data, 0u);
    // the following chunks of the dropped message are ignored
    dataChunk(nullptr, std::string(10, 'x'), 10, 4097);
    EXPECT_TRUE(reassembly_buffer.empty());
}

TEST_F(HmqttDeep, MaximumSizeIsAccepted) {
    dataChunk("/client/configuration", std::string(4096, 'c'), 0, 4096);
    ASSERT_EQ(ut::posted.size(), 1u);
    EXPECT_EQ(ut::posted[0].header.size, 4096u);
}

TEST_F(HmqttDeep, NewMessageRestartsBuffer) {
    dataChunk("/client/configuration", "AAAA", 0, 8); // incomplete
    dataChunk("/client/configuration", "BB", 0, 2);   // a new message replaces it
    ASSERT_EQ(ut::posted.size(), 1u);
    EXPECT_EQ(std::string(ut::posted[0].payload.begin(), ut::posted[0].payload.end()), "BB");
}
