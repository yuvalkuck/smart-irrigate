// components/flash: NvsConfig and init_flash() against the NVS simulation ut::nvs.
#include "ut_mocks.h"
#include "flash.h"

using FlashSmoke = UtTest;
using FlashDeep = UtTest;

// ------------------------------------------------------------------------------------------------
// Smoke
// ------------------------------------------------------------------------------------------------
TEST_F(FlashSmoke, ConstructorOpensSetupPartitionDestructorCloses) {
    {
        NvsConfig cfg;
        EXPECT_TRUE(static_cast<bool>(cfg));
        EXPECT_EQ(nvs_open_from_partition_fake.call_count, 1u);
        EXPECT_STREQ(nvs_open_from_partition_fake.arg0_val, "setup");
        EXPECT_STREQ(nvs_open_from_partition_fake.arg1_val, ".");
        EXPECT_EQ(nvs_open_from_partition_fake.arg2_val, NVS_READWRITE);
    }
    EXPECT_EQ(nvs_close_fake.call_count, 1u);
}

TEST_F(FlashSmoke, InitFlashReturnsOk) {
    EXPECT_EQ(init_flash(), ESP_OK);
}

TEST_F(FlashSmoke, HardwareEnableOperators) {
    EXPECT_EQ(HardwareEnable::SensorSHT | HardwareEnable::SensorBME, 0x18u);
    EXPECT_EQ(HardwareEnable::Enable & HardwareEnable::Battery, 0x400u);
    EXPECT_EQ(SoftwareEnable::Mqtt | SoftwareEnable::Disable, 0x01u);
    EXPECT_EQ(SoftwareEnable::Enable & SoftwareEnable::Mqtt, 0x01u);
}

// ------------------------------------------------------------------------------------------------
// Deep: NvsConfig
// ------------------------------------------------------------------------------------------------
TEST_F(FlashDeep, OpenFailureGivesFalseObject) {
    ut::nvs.openResult = ESP_ERR_NVS_NOT_FOUND;
    NvsConfig cfg;
    EXPECT_FALSE(static_cast<bool>(cfg));
    EXPECT_TRUE(ut::logged("failed", 'E'));
}

TEST_F(FlashDeep, HandleConversionGivesOpenedHandle) {
    ut::nvs.nextHandle = 77;
    NvsConfig cfg;
    EXPECT_EQ(static_cast<nvs_handle_t>(cfg), 77u);
}

TEST_F(FlashDeep, SetStrWritesAndCommits) {
    NvsConfig cfg;
    EXPECT_TRUE(cfg.setStr(SETUP_KEY(WIFI_SSID), "home"));
    EXPECT_EQ(ut::nvs.strings["wifi_ssid"], "home");
    EXPECT_EQ(ut::nvs.commits, 1);
}

TEST_F(FlashDeep, SetStrFailsWhenWriteFails) {
    nvs_set_str_fake.custom_fake = nullptr;
    nvs_set_str_fake.return_val = ESP_FAIL;
    NvsConfig cfg;
    EXPECT_FALSE(cfg.setStr("k", "v"));
    EXPECT_EQ(nvs_commit_fake.call_count, 0u);
}

TEST_F(FlashDeep, SetStrFailsWhenCommitFails) {
    nvs_commit_fake.custom_fake = nullptr;
    nvs_commit_fake.return_val = ESP_FAIL;
    NvsConfig cfg;
    EXPECT_FALSE(cfg.setStr("k", "v"));
}

TEST_F(FlashDeep, GetStrCopiesValue) {
    ut::nvs.strings["mqtt_url"] = "mqtts://broker";
    NvsConfig cfg;
    char buf[32] = {};
    EXPECT_TRUE(cfg.getStr(SETUP_KEY(MQTT_URL), buf, sizeof(buf)));
    EXPECT_STREQ(buf, "mqtts://broker");
}

TEST_F(FlashDeep, GetStrUint8Overload) {
    ut::nvs.strings["wifi_password"] = "secret";
    NvsConfig cfg;
    uint8_t buf[16] = {};
    EXPECT_TRUE(cfg.getStr(SETUP_KEY(WIFI_PASSWORD), buf, sizeof(buf)));
    EXPECT_STREQ(reinterpret_cast<char*>(buf), "secret");
}

TEST_F(FlashDeep, GetStrMissingKeyIsFalseWithoutError) {
    NvsConfig cfg;
    char buf[8];
    EXPECT_FALSE(cfg.getStr("missing", buf, sizeof(buf)));
    EXPECT_FALSE(ut::logged("", 'E'));
}

TEST_F(FlashDeep, GetStrOtherErrorIsLogged) {
    nvs_get_str_fake.custom_fake = nullptr;
    nvs_get_str_fake.return_val = ESP_FAIL;
    NvsConfig cfg;
    char buf[8];
    EXPECT_FALSE(cfg.getStr("k", buf, sizeof(buf)));
    EXPECT_TRUE(ut::logged("getting size", 'E'));
}

TEST_F(FlashDeep, GetStrBufferTooSmall) {
    ut::nvs.strings["k"] = "12345";
    NvsConfig cfg;
    char buf[5]; // needs 6 with the NUL
    EXPECT_FALSE(cfg.getStr("k", buf, sizeof(buf)));
    EXPECT_TRUE(ut::logged("Buffer too small", 'E'));
}

TEST_F(FlashDeep, GetStrBufferExactSize) {
    ut::nvs.strings["k"] = "12345";
    NvsConfig cfg;
    char buf[6];
    EXPECT_TRUE(cfg.getStr("k", buf, sizeof(buf)));
    EXPECT_STREQ(buf, "12345");
}

TEST_F(FlashDeep, GetStrLen) {
    ut::nvs.strings["k"] = "abc";
    NvsConfig cfg;
    EXPECT_EQ(cfg.getStrLen("k"), 4u);
    EXPECT_EQ(cfg.getStrLen("missing"), 0u);
}

TEST_F(FlashDeep, IsStrEmpty) {
    ut::nvs.strings["empty"] = "";
    ut::nvs.strings["full"] = "x";
    NvsConfig cfg;
    EXPECT_TRUE(cfg.isStrEmpty("empty"));
    EXPECT_FALSE(cfg.isStrEmpty("full"));
    EXPECT_TRUE(cfg.isStrEmpty("missing"));
}

TEST_F(FlashDeep, IsStrEmptyOnErrorIsTrue) {
    nvs_get_str_fake.custom_fake = nullptr;
    nvs_get_str_fake.return_val = ESP_FAIL;
    NvsConfig cfg;
    EXPECT_TRUE(cfg.isStrEmpty("k"));
    EXPECT_TRUE(ut::logged("Error checking", 'E'));
}

TEST_F(FlashDeep, GetMask16And32) {
    ut::nvs.setBlob<uint16_t>("enable_softw", 0x0101);
    ut::nvs.setBlob<uint32_t>("enable_hardw", 0x00000444);
    NvsConfig cfg;
    uint16_t sw = 0;
    uint32_t hw = 0;
    EXPECT_TRUE(cfg.getMask(SETUP_KEY(ENABLE_SW), sw));
    EXPECT_TRUE(cfg.getMask(SETUP_KEY(ENABLE_HW), hw));
    EXPECT_EQ(sw, 0x0101);
    EXPECT_EQ(hw, 0x0444u);
}

TEST_F(FlashDeep, GetMaskSizeMismatchFails) {
    ut::nvs.setBlob<uint16_t>("enable_hardw", 0xFFFF); // init_flash stores 2 bytes
    NvsConfig cfg;
    uint32_t hw = 0;
    EXPECT_FALSE(cfg.getMask(SETUP_KEY(ENABLE_HW), hw));
}

TEST_F(FlashDeep, GetMaskMissingKeyFails) {
    NvsConfig cfg;
    uint16_t v = 0;
    EXPECT_FALSE(cfg.getMask("missing", v));
    EXPECT_TRUE(ut::logged("get NVS mask", 'E'));
}

TEST_F(FlashDeep, AddMaskOrsBitsAndCommits) {
    ut::nvs.setBlob<uint16_t>("m", 0x0001);
    NvsConfig cfg;
    EXPECT_TRUE(cfg.addMask("m", static_cast<uint16_t>(0x0100)));
    EXPECT_EQ(ut::nvs.blob<uint16_t>("m"), 0x0101);
    EXPECT_EQ(ut::nvs.commits, 1);
}

TEST_F(FlashDeep, SubMaskAndsBits) {
    ut::nvs.setBlob<uint32_t>("m", 0xFFFF);
    NvsConfig cfg;
    EXPECT_TRUE(cfg.subMask("m", static_cast<uint32_t>(0x00F0)));
    EXPECT_EQ(ut::nvs.blob<uint32_t>("m"), 0x00F0u);
}

TEST_F(FlashDeep, MaskUnchangedDoesNotWrite) {
    ut::nvs.setBlob<uint16_t>("m", 0x0003);
    NvsConfig cfg;
    EXPECT_TRUE(cfg.addMask("m", static_cast<uint16_t>(0x0001)));
    EXPECT_EQ(nvs_set_blob_fake.call_count, 0u);
    EXPECT_EQ(ut::nvs.commits, 0);
}

TEST_F(FlashDeep, MaskOfMissingKeyFails) {
    NvsConfig cfg;
    EXPECT_FALSE(cfg.addMask("missing", static_cast<uint16_t>(1)));
    EXPECT_EQ(nvs_set_blob_fake.call_count, 0u);
}

TEST_F(FlashDeep, MaskWriteFailureFails) {
    ut::nvs.setBlob<uint16_t>("m", 0);
    nvs_set_blob_fake.custom_fake = nullptr;
    nvs_set_blob_fake.return_val = ESP_FAIL;
    NvsConfig cfg;
    EXPECT_FALSE(cfg.addMask("m", static_cast<uint16_t>(1)));
    EXPECT_TRUE(ut::logged("writing NVS mask", 'E'));
}

// ------------------------------------------------------------------------------------------------
// Deep: init_flash
// ------------------------------------------------------------------------------------------------
TEST_F(FlashDeep, InitFlashCreatesAllDefaultKeys) {
    ASSERT_EQ(init_flash(), ESP_OK);
    for (const char* key : {"wifi_ssid", "wifi_password", "device_unique", "mqtt_url", "mqtt_uname", "mqtt_pword",
                            "ntp_server", "locale_tz"}) {
        ASSERT_TRUE(ut::nvs.strings.count(key)) << key;
        EXPECT_EQ(ut::nvs.strings[key], "") << key; // utest generates default_initiate.h with empty values
    }
    // CONFIG_DEVICE_DEFAULT_SW_HW_ENABLE == 1: both masks 0xFFFF, stored as 2 bytes
    EXPECT_EQ(ut::nvs.blobs["enable_softw"].size(), 2u);
    EXPECT_EQ(ut::nvs.blob<uint16_t>("enable_softw"), 0xFFFF);
    EXPECT_EQ(ut::nvs.blob<uint16_t>("enable_hardw"), 0xFFFF);
    EXPECT_EQ(ut::nvs.commits, 1);
    EXPECT_EQ(ut::nvs.closed, 1);
}

TEST_F(FlashDeep, InitFlashKeepsExistingValues) {
    ut::nvs.strings["wifi_ssid"] = "mine";
    ut::nvs.setBlob<uint16_t>("enable_hardw", 0x0004);
    ASSERT_EQ(init_flash(), ESP_OK);
    EXPECT_EQ(ut::nvs.strings["wifi_ssid"], "mine");
    EXPECT_EQ(ut::nvs.blob<uint16_t>("enable_hardw"), 0x0004);
}

TEST_F(FlashDeep, InitFlashErasesOnNoFreePages) {
    esp_err_t seq[] = {ESP_ERR_NVS_NO_FREE_PAGES, ESP_OK};
    SET_RETURN_SEQ(nvs_flash_init, seq, 2);
    EXPECT_EQ(init_flash(), ESP_OK);
    EXPECT_EQ(nvs_flash_erase_fake.call_count, 1u);
    EXPECT_EQ(nvs_flash_init_fake.call_count, 2u);
}

TEST_F(FlashDeep, InitFlashErasesOnNewVersion) {
    esp_err_t seq[] = {ESP_ERR_NVS_NEW_VERSION_FOUND, ESP_OK};
    SET_RETURN_SEQ(nvs_flash_init, seq, 2);
    EXPECT_EQ(init_flash(), ESP_OK);
    EXPECT_EQ(nvs_flash_erase_fake.call_count, 1u);
}

TEST_F(FlashDeep, InitFlashOtherInitErrorIsNotReturned) {
    // current behaviour: only NO_FREE_PAGES / NEW_VERSION_FOUND are handled, other errors are ignored
    nvs_flash_init_fake.return_val = ESP_ERR_NO_MEM;
    EXPECT_EQ(init_flash(), ESP_OK);
    EXPECT_EQ(nvs_flash_erase_fake.call_count, 0u);
}

// KNOWN BUG (fails until fixed): any nvs_flash_init error other than NO_FREE_PAGES / NEW_VERSION_FOUND is
// ignored and init_flash returns ESP_OK.
TEST_F(FlashDeep, InitFlashOtherInitErrorIsReturned) {
    nvs_flash_init_fake.return_val = ESP_ERR_NO_MEM;
    EXPECT_EQ(init_flash(), ESP_ERR_NO_MEM);
    EXPECT_EQ(nvs_flash_erase_fake.call_count, 0u); // not an erase case
}

// KNOWN BUG (fails until fixed): HardwareEnable is a uint32_t and every reader (SensorPlatform, the web
// server) uses 32 bit, but init_flash stores the default as uint16_t (2 bytes).
TEST_F(FlashDeep, HardwareMaskIsStoredAs32Bit) {
    ASSERT_EQ(init_flash(), ESP_OK);
    EXPECT_EQ(ut::nvs.blobs["enable_hardw"].size(), sizeof(uint32_t));
    NvsConfig cfg;
    uint32_t hw = 0;
    EXPECT_TRUE(cfg.getMask(SETUP_KEY(ENABLE_HW), hw));
    EXPECT_EQ(hw, 0xFFFFu);
}

TEST_F(FlashDeep, InitFlashEraseFailureIsReturned) {
    nvs_flash_init_fake.return_val = ESP_ERR_NVS_NO_FREE_PAGES;
    nvs_flash_erase_fake.return_val = ESP_FAIL;
    EXPECT_EQ(init_flash(), ESP_FAIL);
    EXPECT_EQ(nvs_flash_init_partition_fake.call_count, 0u);
}

TEST_F(FlashDeep, InitFlashReinitFailureIsReturned) {
    esp_err_t seq[] = {ESP_ERR_NVS_NO_FREE_PAGES, ESP_ERR_NO_MEM};
    SET_RETURN_SEQ(nvs_flash_init, seq, 2);
    EXPECT_EQ(init_flash(), ESP_ERR_NO_MEM);
}

TEST_F(FlashDeep, InitFlashErasesSetupPartitionOnInitFailure) {
    esp_err_t seq[] = {ESP_FAIL, ESP_OK};
    SET_RETURN_SEQ(nvs_flash_init_partition, seq, 2);
    EXPECT_EQ(init_flash(), ESP_OK);
    EXPECT_EQ(nvs_flash_erase_partition_fake.call_count, 1u);
    EXPECT_STREQ(nvs_flash_erase_partition_fake.arg0_val, "setup");
}

TEST_F(FlashDeep, InitFlashSetupPartitionEraseFailure) {
    nvs_flash_init_partition_fake.return_val = ESP_FAIL;
    nvs_flash_erase_partition_fake.return_val = ESP_ERR_NOT_FOUND;
    EXPECT_EQ(init_flash(), ESP_ERR_NOT_FOUND);
}

TEST_F(FlashDeep, InitFlashSetupPartitionReinitFailure) {
    esp_err_t seq[] = {ESP_FAIL, ESP_ERR_NO_MEM};
    SET_RETURN_SEQ(nvs_flash_init_partition, seq, 2);
    EXPECT_EQ(init_flash(), ESP_ERR_NO_MEM);
}

TEST_F(FlashDeep, InitFlashOpenFailureIsReturned) {
    ut::nvs.openResult = ESP_ERR_NVS_NOT_FOUND;
    EXPECT_EQ(init_flash(), ESP_ERR_NVS_NOT_FOUND);
    EXPECT_EQ(nvs_set_str_fake.call_count, 0u);
}

TEST_F(FlashDeep, InitFlashCommitFailureStillOk) {
    nvs_commit_fake.custom_fake = nullptr;
    nvs_commit_fake.return_val = ESP_FAIL;
    EXPECT_EQ(init_flash(), ESP_OK);
    EXPECT_TRUE(ut::logged("nvs_commit", 'E'));
}
