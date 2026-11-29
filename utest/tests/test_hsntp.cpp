// components/hsntp: init_sntp() / start_sntp() through the public API.
#include "ut_mocks.h"
#include "hsntp.h"

namespace {

esp_sntp_config_t gConfig;

esp_err_t sntpInit(const esp_sntp_config_t* cfg) {
    gConfig = *cfg;
    return ESP_OK;
}

void syncCb(struct timeval*) {}

class HsntpTest : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        gConfig = {};
        esp_netif_sntp_init_fake.custom_fake = sntpInit;
    }
};

} // namespace

using HsntpSmoke = HsntpTest;
using HsntpDeep = HsntpTest;

TEST_F(HsntpSmoke, InitPassesServerAndCallback) {
    EXPECT_EQ(init_sntp("pool.ntp.org", syncCb), ESP_OK);
    ASSERT_EQ(esp_netif_sntp_init_fake.call_count, 1u);
    EXPECT_STREQ(gConfig.servers[0], "pool.ntp.org");
    EXPECT_EQ(gConfig.num_of_servers, 1u);
    EXPECT_EQ(gConfig.sync_cb, &syncCb);
}

TEST_F(HsntpSmoke, StartStartsService) {
    EXPECT_EQ(start_sntp(), ESP_OK);
    EXPECT_EQ(esp_netif_sntp_start_fake.call_count, 1u);
}

TEST_F(HsntpDeep, InitConfigForDhcpServers) {
    ASSERT_EQ(init_sntp("time.server", syncCb), ESP_OK);
    EXPECT_FALSE(gConfig.start);
    EXPECT_TRUE(gConfig.server_from_dhcp);
    EXPECT_TRUE(gConfig.renew_servers_after_new_IP);
    EXPECT_EQ(gConfig.index_of_first_server, 1u);
    EXPECT_EQ(gConfig.ip_event_to_renew, IP_EVENT_ETH_GOT_IP);
    // defaults of ESP_NETIF_SNTP_DEFAULT_CONFIG kept
    EXPECT_FALSE(gConfig.smooth_sync);
    EXPECT_TRUE(gConfig.wait_for_sync);
}

TEST_F(HsntpDeep, InitFailureAborts) {
    esp_netif_sntp_init_fake.custom_fake = nullptr;
    esp_netif_sntp_init_fake.return_val = ESP_ERR_NO_MEM;
    try {
        init_sntp("x", syncCb);
        FAIL() << "ESP_ERROR_CHECK did not fire";
    } catch (const ut::EspErrorCheck& e) {
        EXPECT_EQ(e.rc, ESP_ERR_NO_MEM);
    }
}

TEST_F(HsntpDeep, StartPrintsConfiguredServers) {
    esp_sntp_getservername_fake.return_val = "pool.ntp.org";
    ASSERT_EQ(start_sntp(), ESP_OK);
    EXPECT_EQ(esp_sntp_getservername_fake.call_count, 2u); // SNTP_MAX_SERVERS 1: once to test, once to print
    EXPECT_TRUE(ut::logged("server 0: pool.ntp.org", 'I'));
}

TEST_F(HsntpDeep, StartSkipsEmptyServerSlots) {
    ASSERT_EQ(start_sntp(), ESP_OK);
    EXPECT_FALSE(ut::logged("server 0"));
}

TEST_F(HsntpDeep, StartFailureAbortsAfterPrinting) {
    esp_netif_sntp_start_fake.return_val = ESP_FAIL;
    EXPECT_THROW(start_sntp(), ut::EspErrorCheck);
    EXPECT_TRUE(ut::logged("List of configured NTP servers"));
}
