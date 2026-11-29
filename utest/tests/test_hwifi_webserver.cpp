// components/hwifi/ap_webserver.cpp: included to reach the static handlers and helpers.
// mod_types_gen.h is the real template with the test table utest/stubs/mod_types_tables.inc.
#include <algorithm>
#include "ut_mocks.h"
#include "ap_webserver.cpp"

namespace {

std::string gResponse;  // all chunks / the single response
bool gEnded = false;    // an empty chunk ended the response
int gChunkCalls = 0;
int gFailChunkAt = 0;   // httpd_resp_send_chunk fails on this call, 0 = never
std::vector<httpd_uri_t> gRoutes;
std::string gBody;      // request body handed out by httpd_req_recv
size_t gRecvOffset = 0;
size_t gRecvStep = 0;   // bytes per httpd_req_recv call, 0 = all
int gRecvTimeouts = 0;  // HTTPD_SOCK_ERR_TIMEOUT answers before data

esp_err_t sendChunk(httpd_req_t*, const char* buf, ssize_t len) {
    ++gChunkCalls;
    if (gFailChunkAt && gChunkCalls == gFailChunkAt) return ESP_FAIL;
    if (buf == nullptr || len == 0) {
        gEnded = true;
        return ESP_OK;
    }
    gResponse.append(buf, len == HTTPD_RESP_USE_STRLEN ? std::strlen(buf) : static_cast<size_t>(len));
    return ESP_OK;
}

esp_err_t sendWhole(httpd_req_t*, const char* buf, ssize_t len) {
    gResponse.assign(buf, len == HTTPD_RESP_USE_STRLEN ? std::strlen(buf) : static_cast<size_t>(len));
    return ESP_OK;
}

esp_err_t registerRoute(httpd_handle_t, const httpd_uri_t* uri) {
    gRoutes.push_back(*uri); // the httpd_uri_t is a stack object of register_routes
    return ESP_OK;
}

esp_err_t startServer(httpd_handle_t* handle, const httpd_config_t*) {
    *handle = reinterpret_cast<httpd_handle_t>(0x5E);
    return ESP_OK;
}

int recvBody(httpd_req_t*, char* buf, size_t len) {
    if (gRecvTimeouts > 0) {
        --gRecvTimeouts;
        return HTTPD_SOCK_ERR_TIMEOUT;
    }
    size_t n = std::min(len, gBody.size() - gRecvOffset);
    if (gRecvStep) n = std::min(n, gRecvStep);
    std::memcpy(buf, gBody.data() + gRecvOffset, n);
    gRecvOffset += n;
    return static_cast<int>(n);
}

class WebserverTest : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        gResponse.clear();
        gEnded = false;
        gChunkCalls = 0;
        gFailChunkAt = 0;
        gRoutes.clear();
        gBody.clear();
        gRecvOffset = 0;
        gRecvStep = 0;
        gRecvTimeouts = 0;
        httpd_resp_send_chunk_fake.custom_fake = sendChunk;
        httpd_resp_send_fake.custom_fake = sendWhole;
        httpd_register_uri_handler_fake.custom_fake = registerRoute;
        httpd_start_fake.custom_fake = startServer;
        httpd_req_recv_fake.custom_fake = recvBody;
    }

    esp_err_t post(const std::string& body) {
        gBody = body;
        httpd_req_t req{};
        req.content_len = body.size();
        return post_handler(&req);
    }

    const httpd_uri_t* route(const char* uri, httpd_method_t method) {
        for (const auto& r : gRoutes) {
            if (std::strcmp(r.uri, uri) == 0 && r.method == method) return &r;
        }
        return nullptr;
    }
};

} // namespace

using WebserverSmoke = WebserverTest;
using WebserverDeep = WebserverTest;

// ------------------------------------------------------------------------------------------------
// server and routes
// ------------------------------------------------------------------------------------------------
TEST_F(WebserverSmoke, StartRegistersRoutes) {
    EXPECT_EQ(start_webserver(), reinterpret_cast<httpd_handle_t>(0x5E));
    ASSERT_EQ(gRoutes.size(), 5u);
    EXPECT_NE(route("/", HTTP_GET), nullptr);
    EXPECT_NE(route("/api", HTTP_GET), nullptr);
    EXPECT_NE(route("/api/restart", HTTP_POST), nullptr);
    EXPECT_NE(route("/api/status", HTTP_GET), nullptr);
    EXPECT_NE(route("/api/set", HTTP_POST), nullptr);
}

TEST_F(WebserverSmoke, StatusIsJsonAndEnds) {
    httpd_req_t req{};
    EXPECT_EQ(get_status_handler(&req), ESP_OK);
    EXPECT_STREQ(httpd_resp_set_type_fake.arg1_val, "application/json");
    EXPECT_TRUE(gEnded);
    EXPECT_EQ(gResponse.front(), '{');
    EXPECT_EQ(gResponse.back(), '}');
}

TEST_F(WebserverDeep, StartMemorySettings) {
    static httpd_config_t seen;
    httpd_start_fake.custom_fake = [](httpd_handle_t* h, const httpd_config_t* c) -> esp_err_t {
        seen = *c;
        *h = reinterpret_cast<httpd_handle_t>(0x5E);
        return ESP_OK;
    };
    start_webserver();
    EXPECT_EQ(seen.stack_size, 4096u);
    EXPECT_EQ(seen.max_open_sockets, 2);
    EXPECT_EQ(seen.max_uri_handlers, 4);
    EXPECT_EQ(seen.recv_wait_timeout, 2);
    EXPECT_EQ(seen.send_wait_timeout, 2);
}

TEST_F(WebserverDeep, StartFailureReturnsNullAndRegistersNothing) {
    httpd_start_fake.custom_fake = nullptr;
    httpd_start_fake.return_val = ESP_FAIL;
    EXPECT_EQ(start_webserver(), nullptr);
    EXPECT_TRUE(gRoutes.empty());
}

TEST_F(WebserverDeep, RoutesBindHandlers) {
    start_webserver();
    EXPECT_EQ(route("/", HTTP_GET)->handler, &get_rootpage);
    EXPECT_EQ(route("/api", HTTP_GET)->handler, &get_version_handler);
    EXPECT_EQ(route("/api/restart", HTTP_POST)->handler, &get_command_restart);
    EXPECT_EQ(route("/api/status", HTTP_GET)->handler, &get_status_handler);
    EXPECT_EQ(route("/api/set", HTTP_POST)->handler, &post_handler);
}

TEST_F(WebserverDeep, RootPageSendsNothing) {
    httpd_req_t req{};
    EXPECT_EQ(get_rootpage(&req), ESP_OK);
    EXPECT_EQ(httpd_resp_send_fake.call_count + httpd_resp_send_chunk_fake.call_count, 0u);
}

TEST_F(WebserverDeep, VersionReply) {
    httpd_req_t req{};
    EXPECT_EQ(get_version_handler(&req), ESP_OK);
    EXPECT_EQ(gResponse, R"({"device"="0.0.0.0","esp-idf"="v6.1-ut"})");
}

TEST_F(WebserverDeep, RestartRestarts) {
    httpd_req_t req{};
    EXPECT_EQ(get_command_restart(&req), ESP_OK);
    EXPECT_EQ(esp_restart_fake.call_count, 1u);
}

// ------------------------------------------------------------------------------------------------
// helpers
// ------------------------------------------------------------------------------------------------
TEST_F(WebserverDeep, DecodeHexLittleEndian) {
    uint32_t out = 0;
    EXPECT_EQ(decode_hex_le("4404", out), 2u);
    EXPECT_EQ(out, 0x0444u);
    EXPECT_EQ(decode_hex_le("44040000", out), 4u);
    EXPECT_EQ(out, 0x0444u);
    EXPECT_EQ(decode_hex_le("aBcD", out), 2u);
    EXPECT_EQ(out, 0xCDABu);
    EXPECT_EQ(decode_hex_le("ffffffff", out), 4u);
    EXPECT_EQ(out, 0xFFFFFFFFu);
}

TEST_F(WebserverDeep, DecodeHexRejectsBadInput) {
    uint32_t out = 0;
    EXPECT_EQ(decode_hex_le("", out), 0u);
    EXPECT_EQ(decode_hex_le("123", out), 0u);
    EXPECT_EQ(decode_hex_le("123456", out), 0u);
    EXPECT_EQ(decode_hex_le("12g4", out), 0u);
    EXPECT_EQ(decode_hex_le("1234567890", out), 0u);
}

TEST_F(WebserverDeep, SendEscapedQuotesBackslashAndControl) {
    httpd_req_t req{};
    EXPECT_TRUE(send_escaped(&req, "a\"b\\c\nd\x01"));
    EXPECT_EQ(gResponse, "a\\\"b\\\\c\\u000ad\\u0001");
}

TEST_F(WebserverDeep, SendEscapedLongStringInChunks) {
    httpd_req_t req{};
    const std::string text(200, 'x');
    EXPECT_TRUE(send_escaped(&req, text.c_str()));
    EXPECT_EQ(gResponse, text);
    EXPECT_GT(gChunkCalls, 1);
}

TEST_F(WebserverDeep, SendEscapedEmptySendsNothing) {
    httpd_req_t req{};
    EXPECT_TRUE(send_escaped(&req, ""));
    EXPECT_EQ(gChunkCalls, 0);
}

TEST_F(WebserverDeep, SendEscapedChunkFailure) {
    gFailChunkAt = 1;
    httpd_req_t req{};
    EXPECT_FALSE(send_escaped(&req, std::string(100, 'x').c_str()));
}

TEST_F(WebserverDeep, ReadMaskWidth) {
    ut::nvs.setBlob<uint16_t>("m16", 0x1234);
    ut::nvs.setBlob<uint32_t>("m32", 0x12345678);
    NvsConfig cfg;
    uint32_t out = 0;
    EXPECT_TRUE(read_mask(cfg, "m16", 16, out));
    EXPECT_EQ(out, 0x1234u);
    EXPECT_TRUE(read_mask(cfg, "m32", 32, out));
    EXPECT_EQ(out, 0x12345678u);
    EXPECT_FALSE(read_mask(cfg, "m16", 32, out)); // stored size differs
}

// ------------------------------------------------------------------------------------------------
// GET /api/status
// ------------------------------------------------------------------------------------------------
TEST_F(WebserverDeep, StatusDocumentWithValues) {
    ut::nvs.strings["wifi_ssid"] = "Home \"Net\"";
    ut::nvs.setBlob<uint32_t>("enable_hardw", 0x00000004); // shift 2 set, shift 0 clear
    httpd_req_t req{};
    ASSERT_EQ(get_status_handler(&req), ESP_OK);
    EXPECT_EQ(gResponse,
              R"({"format":{"ver":1})"
              R"(,"network":{"title":"Network","return":"key","properties":{)"
              R"("ssid":{"title":"Wi-Fi SSID","key":"wifi_ssid","default":"","range":[1,32],"value":"Home \"Net\""},)"
              R"("password":{"title":"Wi-Fi password","key":"wifi_password","default":"","mask":true}}})"
              R"(,"hardware":{"title":"Hardware","return":"mask","key":"enable_hardw","bits":32,"properties":{)"
              R"("display":{"title":"Display","default":false,"shift":0,"value":false},)"
              R"("platform":{"title":"Sensor platform","default":true,"shift":2,"value":true}}}})");
}

TEST_F(WebserverDeep, StatusWithoutNvsValuesHasNoValueFields) {
    httpd_req_t req{};
    ASSERT_EQ(get_status_handler(&req), ESP_OK);
    EXPECT_EQ(gResponse.find("\"value\""), std::string::npos);
}

TEST_F(WebserverDeep, StatusChunkFailureIsFail) {
    gFailChunkAt = 3;
    httpd_req_t req{};
    EXPECT_EQ(get_status_handler(&req), ESP_FAIL);
    EXPECT_FALSE(gEnded);
}

// ------------------------------------------------------------------------------------------------
// POST /api/set
// ------------------------------------------------------------------------------------------------
TEST_F(WebserverDeep, PostStringsAreStored) {
    EXPECT_EQ(post("[string]\nwifi_ssid=MySSID\r\nwifi_password=secret\n"), ESP_OK);
    EXPECT_EQ(ut::nvs.strings["wifi_ssid"], "MySSID");
    EXPECT_EQ(ut::nvs.strings["wifi_password"], "secret");
    EXPECT_TRUE(gEnded);
}

TEST_F(WebserverDeep, PostWithoutSectionIsString) {
    EXPECT_EQ(post("mqtt_url=mqtts://b:8883"), ESP_OK);
    EXPECT_EQ(ut::nvs.strings["mqtt_url"], "mqtts://b:8883");
}

TEST_F(WebserverDeep, PostValueKeepsLaterEquals) {
    EXPECT_EQ(post("wifi_password=a=b"), ESP_OK);
    EXPECT_EQ(ut::nvs.strings["wifi_password"], "a=b");
}

TEST_F(WebserverDeep, PostLongStringIsCut) {
    EXPECT_EQ(post("wifi_ssid=" + std::string(200, 's')), ESP_OK);
    EXPECT_EQ(ut::nvs.strings["wifi_ssid"].size(), 127u);
    EXPECT_TRUE(ut::logged("cut wifi_ssid", 'W'));
}

TEST_F(WebserverDeep, PostBinary32SetsMask) {
    ut::nvs.setBlob<uint32_t>("enable_hardw", 0xFFFFFFFF);
    EXPECT_EQ(post("[binary]\nenable_hardw=44040000"), ESP_OK);
    EXPECT_EQ(ut::nvs.blob<uint32_t>("enable_hardw"), 0x00000444u);
}

TEST_F(WebserverDeep, PostBinary16SetsMaskFromZero) {
    ut::nvs.setBlob<uint16_t>("enable_softw", 0x0000);
    EXPECT_EQ(post("[binary]\nenable_softw=0100"), ESP_OK);
    EXPECT_EQ(ut::nvs.blob<uint16_t>("enable_softw"), 0x0001);
}

TEST_F(WebserverDeep, PostBadBinaryIgnored) {
    ut::nvs.setBlob<uint16_t>("enable_softw", 0x00FF);
    EXPECT_EQ(post("[binary]\nenable_softw=123"), ESP_OK);
    EXPECT_EQ(ut::nvs.blob<uint16_t>("enable_softw"), 0x00FF);
    EXPECT_TRUE(ut::logged("bad binary value", 'W'));
}

TEST_F(WebserverDeep, PostNumberSectionIgnored) {
    EXPECT_EQ(post("[number]\nvalves=3\n[string]\nntp_server=pool"), ESP_OK);
    EXPECT_EQ(ut::nvs.strings.count("valves"), 0u);
    EXPECT_EQ(ut::nvs.strings["ntp_server"], "pool");
    EXPECT_TRUE(ut::logged("number sections are not supported", 'W'));
}

TEST_F(WebserverDeep, PostLineWithoutEqualsIgnored) {
    EXPECT_EQ(post("garbage\nlocale_tz=UTC0"), ESP_OK);
    EXPECT_EQ(ut::nvs.strings["locale_tz"], "UTC0");
    EXPECT_TRUE(ut::logged("no '=' in line: garbage", 'W'));
}

TEST_F(WebserverDeep, PostEmptyOrTooLargeFails) {
    EXPECT_EQ(post(""), ESP_FAIL);
    EXPECT_EQ(post(std::string(1024, 'a')), ESP_FAIL);
    EXPECT_EQ(httpd_req_recv_fake.call_count, 0u);
}

TEST_F(WebserverDeep, PostReceivesInPiecesAndRetriesTimeout) {
    gRecvStep = 3;
    gRecvTimeouts = 2;
    EXPECT_EQ(post("wifi_ssid=Piecewise"), ESP_OK);
    EXPECT_EQ(ut::nvs.strings["wifi_ssid"], "Piecewise");
}

TEST_F(WebserverDeep, PostSocketErrorFails) {
    httpd_req_recv_fake.custom_fake = nullptr;
    httpd_req_recv_fake.return_val = HTTPD_SOCK_ERR_FAIL;
    EXPECT_EQ(post("wifi_ssid=x"), ESP_FAIL);
    EXPECT_EQ(nvs_set_str_fake.call_count, 0u);
}
