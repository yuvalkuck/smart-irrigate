// components/hwifi/soft_ap.cpp: included to reach the static handler, setAddressAP and genDefaultSSID.
#include <algorithm>
#include <arpa/inet.h>

#include "ut_mocks.h"
#include "soft_ap.cpp"

// start_webserver() is in ap_webserver.cpp (own test); here a fake behind the C++ declaration
FAKE_VALUE_FUNC(void*, fake_start_webserver);
void* start_webserver() { return fake_start_webserver(); }

namespace {

esp_netif_t* const kApNetif = reinterpret_cast<esp_netif_t*>(0xA9);
wifi_config_t gWifiConfig;
esp_netif_ip_info_t gIpInfo;

esp_err_t setConfig(wifi_interface_t, wifi_config_t* cfg) {
    gWifiConfig = *cfg;
    return ESP_OK;
}

esp_err_t setIpInfo(esp_netif_t*, const esp_netif_ip_info_t* info) {
    gIpInfo = *info;
    return ESP_OK;
}

esp_err_t readMac(uint8_t* mac, esp_mac_type_t) {
    const uint8_t value[6] = {0x40, 0x4c, 0xca, 0x01, 0x02, 0xff};
    std::memcpy(mac, value, 6);
    return ESP_OK;
}

std::string ip(uint32_t addr) {
    in_addr a{addr};
    return inet_ntoa(a);
}

class HwifiSoftApTest : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        RESET_FAKE(fake_start_webserver);
        server_instance = nullptr;
        gWifiConfig = {};
        gIpInfo = {};
        esp_netif_create_default_wifi_ap_fake.return_val = kApNetif;
        esp_wifi_set_config_fake.custom_fake = setConfig;
        esp_netif_set_ip_info_fake.custom_fake = setIpInfo;
        esp_read_mac_fake.custom_fake = readMac;
    }
};

} // namespace

using HwifiSoftApSmoke = HwifiSoftApTest;
using HwifiSoftApDeep = HwifiSoftApTest;

TEST_F(HwifiSoftApSmoke, InitConfiguresAccessPoint) {
    init_wifi_softap();
    EXPECT_EQ(esp_wifi_set_mode_fake.arg0_val, WIFI_MODE_AP);
    EXPECT_EQ(esp_wifi_set_config_fake.arg0_val, WIFI_IF_AP);
    EXPECT_EQ(esp_event_handler_instance_register_fake.arg2_val, &wifiEventHandlerSoftAP);
}

TEST_F(HwifiSoftApDeep, InitApSettings) {
    init_wifi_softap();
    EXPECT_STREQ(reinterpret_cast<char*>(gWifiConfig.ap.password), "56784321"); // CONFIG_DEVICE_DEFAULT_WPK_PASSWORD
    EXPECT_EQ(gWifiConfig.ap.authmode, WIFI_AUTH_WPA2_WPA3_PSK);
    EXPECT_EQ(gWifiConfig.ap.max_connection, 1);
    EXPECT_EQ(gWifiConfig.ap.channel, 0);
    EXPECT_FALSE(gWifiConfig.ap.pmf_cfg.required);
}

TEST_F(HwifiSoftApDeep, InitSsidFromMacWhenNoDefault) {
    init_wifi_softap(); // CONFIG_DEVICE_DEFAULT_UNIQUE_SSID is ""
    const std::string ssid(reinterpret_cast<char*>(gWifiConfig.ap.ssid), gWifiConfig.ap.ssid_len);
    EXPECT_EQ(ssid, "Irrigate404cca0102ff");
    EXPECT_EQ(esp_read_mac_fake.arg1_val, ESP_MAC_WIFI_STA);
}

TEST_F(HwifiSoftApDeep, SsidFallbackWhenMacFails) {
    esp_read_mac_fake.custom_fake = nullptr;
    esp_read_mac_fake.return_val = ESP_FAIL;
    char buff[32] = {};
    genDefaultSSID(buff);
    EXPECT_STREQ(buff, DEFAULT_STATIC_SSID_NAME);
    EXPECT_TRUE(ut::logged("Failed to read MAC address", 'W'));
}

TEST_F(HwifiSoftApDeep, SetAddressApUsesKconfigGatewayAndMask) {
    setAddressAP(kApNetif);
    EXPECT_EQ(ip(gIpInfo.ip.addr), "192.168.3.1");
    EXPECT_EQ(ip(gIpInfo.gw.addr), "192.168.3.1");
    EXPECT_EQ(ip(gIpInfo.netmask.addr), "255.255.255.0");
}

TEST_F(HwifiSoftApDeep, SetAddressApStopsDhcpBeforeChangeAndRestarts) {
    setAddressAP(kApNetif);
    EXPECT_EQ(esp_netif_dhcps_stop_fake.arg0_val, kApNetif);
    EXPECT_EQ(esp_netif_dhcps_start_fake.arg0_val, kApNetif);
    EXPECT_LT(ut::callPos(esp_netif_dhcps_stop), ut::callPos(esp_netif_set_ip_info));
    EXPECT_LT(ut::callPos(esp_netif_set_ip_info), ut::callPos(esp_netif_dhcps_start));
    EXPECT_NE(ut::callPos(esp_netif_dhcps_start), SIZE_MAX);
}

TEST_F(HwifiSoftApDeep, SetAddressApDhcpStopFailureAborts) {
    esp_netif_dhcps_stop_fake.return_val = ESP_ERR_INVALID_STATE;
    EXPECT_THROW(setAddressAP(kApNetif), ut::EspErrorCheck);
    EXPECT_EQ(esp_netif_set_ip_info_fake.call_count, 0u);
}

TEST_F(HwifiSoftApDeep, StationConnectedStartsWebserver) {
    fake_start_webserver_fake.return_val = reinterpret_cast<void*>(0x5E);
    wifiEventHandlerSoftAP(nullptr, WIFI_EVENT, WIFI_EVENT_AP_STACONNECTED, nullptr);
    EXPECT_EQ(fake_start_webserver_fake.call_count, 1u);
    EXPECT_EQ(server_instance, reinterpret_cast<void*>(0x5E));
    EXPECT_EQ(esp_wifi_connect_fake.call_count, 1u);
}

TEST_F(HwifiSoftApDeep, StationDisconnectedStopsWebserver) {
    server_instance = reinterpret_cast<httpd_handle_t>(0x5E);
    wifiEventHandlerSoftAP(nullptr, WIFI_EVENT, WIFI_EVENT_AP_STADISCONNECTED, nullptr);
    EXPECT_EQ(httpd_stop_fake.arg0_val, reinterpret_cast<httpd_handle_t>(0x5E));
    EXPECT_EQ(esp_wifi_connect_fake.call_count, 1u);
}

TEST_F(HwifiSoftApDeep, OtherEventsIgnored) {
    wifiEventHandlerSoftAP(nullptr, WIFI_EVENT, WIFI_EVENT_AP_START, nullptr);
    EXPECT_EQ(fake_start_webserver_fake.call_count, 0u);
    EXPECT_EQ(httpd_stop_fake.call_count, 0u);
}
