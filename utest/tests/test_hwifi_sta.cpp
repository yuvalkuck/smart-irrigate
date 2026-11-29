// components/hwifi/hwifi_sta.cpp: included to reach the static event handler and responder task.
#include "ut_mocks.h"
#include "hwifi_sta.cpp"

namespace {

wifi_config_t gWifiConfig;
std::vector<std::pair<std::string, int32_t>> gRegistered;

esp_err_t setConfig(wifi_interface_t, wifi_config_t* cfg) {
    gWifiConfig = *cfg;
    return ESP_OK;
}

esp_err_t registerHandler(esp_event_base_t base, int32_t id, esp_event_handler_t, void*,
                          esp_event_handler_instance_t*) {
    gRegistered.emplace_back(base, id);
    return ESP_OK;
}

class HwifiStaTest : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        wifiEventGroup = nullptr;
        gWifiConfig = {};
        gRegistered.clear();
        esp_wifi_set_config_fake.custom_fake = setConfig;
        esp_event_handler_instance_register_fake.custom_fake = registerHandler;
        ut::nvs.strings["wifi_ssid"] = "HomeNet";
        ut::nvs.strings["wifi_password"] = "hunter22";
    }
};

} // namespace

using HwifiStaSmoke = HwifiStaTest;
using HwifiStaDeep = HwifiStaTest;

TEST_F(HwifiStaSmoke, InitConfiguresStation) {
    init_wifi_sta();
    EXPECT_EQ(esp_netif_init_fake.call_count, 1u);
    EXPECT_EQ(esp_netif_create_default_wifi_sta_fake.call_count, 1u);
    EXPECT_EQ(esp_wifi_init_fake.call_count, 1u);
    EXPECT_EQ(esp_wifi_set_mode_fake.arg0_val, WIFI_MODE_STA);
    EXPECT_EQ(esp_wifi_set_config_fake.arg0_val, WIFI_IF_STA);
}

TEST_F(HwifiStaSmoke, StartStartsWifiAndResponderTask) {
    start_wifi();
    EXPECT_EQ(esp_wifi_start_fake.call_count, 1u);
    ASSERT_EQ(xTaskCreate_fake.call_count, 1u);
    EXPECT_EQ(xTaskCreate_fake.arg0_val, &vEventResponderTask);
    EXPECT_STREQ(xTaskCreate_fake.arg1_val, "EventResponder");
    EXPECT_EQ(xTaskCreate_fake.arg2_val, 2048u);
    EXPECT_EQ(xTaskCreate_fake.arg4_val, tskIDLE_PRIORITY + 1);
}

TEST_F(HwifiStaDeep, InitCredentialsFromNvs) {
    init_wifi_sta();
    EXPECT_STREQ(reinterpret_cast<char*>(gWifiConfig.sta.ssid), "HomeNet");
    EXPECT_STREQ(reinterpret_cast<char*>(gWifiConfig.sta.password), "hunter22");
}

TEST_F(HwifiStaDeep, InitMissingCredentialsLeavesEmpty) {
    ut::nvs.strings.clear();
    init_wifi_sta();
    EXPECT_EQ(gWifiConfig.sta.ssid[0], 0);
    EXPECT_EQ(gWifiConfig.sta.password[0], 0);
    EXPECT_EQ(esp_wifi_set_config_fake.call_count, 1u);
}

TEST_F(HwifiStaDeep, InitRegistersWifiAndGotIpHandlers) {
    init_wifi_sta();
    ASSERT_EQ(gRegistered.size(), 2u);
    EXPECT_EQ(gRegistered[0].first, "WIFI_EVENT");
    EXPECT_EQ(gRegistered[0].second, ESP_EVENT_ANY_ID);
    EXPECT_EQ(gRegistered[1].first, "IP_EVENT");
    EXPECT_EQ(gRegistered[1].second, IP_EVENT_STA_GOT_IP);
    EXPECT_EQ(esp_event_handler_instance_register_fake.arg2_val, &wifiEventHandlerSTA);
}

TEST_F(HwifiStaDeep, InitFailureAborts) {
    esp_wifi_init_fake.return_val = ESP_ERR_NO_MEM;
    EXPECT_THROW(init_wifi_sta(), ut::EspErrorCheck);
    EXPECT_EQ(esp_wifi_set_mode_fake.call_count, 0u);
}

TEST_F(HwifiStaDeep, StaStartConnects) {
    wifiEventHandlerSTA(nullptr, WIFI_EVENT, WIFI_EVENT_STA_START, nullptr);
    EXPECT_EQ(esp_wifi_connect_fake.call_count, 1u);
}

TEST_F(HwifiStaDeep, DisconnectReconnects) {
    wifiEventHandlerSTA(nullptr, WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, nullptr);
    EXPECT_EQ(esp_wifi_connect_fake.call_count, 1u);
    EXPECT_TRUE(ut::logged("Retrying connection"));
}

TEST_F(HwifiStaDeep, GotIpSetsConnectedBit) {
    wifiEventGroup = reinterpret_cast<EventGroupHandle_t>(0xE6);
    ip_event_got_ip_t event{};
    event.ip_info.ip.addr = 0x0A03A8C0; // 192.168.3.10 in network order
    wifiEventHandlerSTA(nullptr, IP_EVENT, IP_EVENT_STA_GOT_IP, &event);
    ASSERT_EQ(xEventGroupSetBits_fake.call_count, 1u);
    EXPECT_EQ(xEventGroupSetBits_fake.arg0_val, wifiEventGroup);
    EXPECT_EQ(xEventGroupSetBits_fake.arg1_val, static_cast<EventBits_t>(BIT0));
    EXPECT_TRUE(ut::logged("Connected! IP: 192.168.3.10"));
}

// KNOWN BUG (fails until fixed): wifiEventGroup is created inside the responder task, which starts after
// esp_wifi_start(). A got-IP event before that calls xEventGroupSetBits(nullptr, ...).
TEST_F(HwifiStaDeep, GotIpBeforeResponderTaskDoesNotUseNullGroup) {
    ASSERT_EQ(wifiEventGroup, nullptr);
    ip_event_got_ip_t event{};
    wifiEventHandlerSTA(nullptr, IP_EVENT, IP_EVENT_STA_GOT_IP, &event);
    for (unsigned i = 0; i < xEventGroupSetBits_fake.call_count; ++i) {
        EXPECT_NE(xEventGroupSetBits_fake.arg0_history[i], nullptr);
    }
}

TEST_F(HwifiStaDeep, OtherEventsIgnored) {
    wifiEventHandlerSTA(nullptr, WIFI_EVENT, WIFI_EVENT_STA_CONNECTED, nullptr);
    wifiEventHandlerSTA(nullptr, IP_EVENT, IP_EVENT_STA_LOST_IP, nullptr);
    EXPECT_EQ(esp_wifi_connect_fake.call_count, 0u);
    EXPECT_EQ(xEventGroupSetBits_fake.call_count, 0u);
}

TEST_F(HwifiStaDeep, ResponderTaskCreatesGroupAndWaitsForBit0) {
    vEventResponderTask(nullptr);
    EXPECT_EQ(xEventGroupCreate_fake.call_count, 1u);
    EXPECT_EQ(wifiEventGroup, xEventGroupCreate_fake.return_val);
    ASSERT_EQ(xEventGroupWaitBits_fake.call_count, 1u);
    EXPECT_EQ(xEventGroupWaitBits_fake.arg1_val, static_cast<EventBits_t>(BIT0));
    EXPECT_EQ(xEventGroupWaitBits_fake.arg2_val, pdFALSE);
    EXPECT_EQ(xEventGroupWaitBits_fake.arg4_val, portMAX_DELAY);
}

TEST_F(HwifiStaDeep, ResponderTaskAssertsOnNoGroup) {
    xEventGroupCreate_fake.return_val = nullptr;
    EXPECT_THROW(vEventResponderTask(nullptr), ut::AssertFailed);
}

TEST_F(HwifiStaDeep, StartFailureAborts) {
    esp_wifi_start_fake.return_val = ESP_FAIL;
    EXPECT_THROW(start_wifi(), ut::EspErrorCheck);
    EXPECT_EQ(xTaskCreate_fake.call_count, 0u);
}
