#include "ut_mocks.h"

#include <arpa/inet.h>
#include <cstdarg>
#include <cstdio>

DEFINE_FFF_GLOBALS;

ESP_EVENT_DEFINE_BASE(WIFI_EVENT);
ESP_EVENT_DEFINE_BASE(IP_EVENT);

DEFINE_FAKE_VOID_FUNC(esp_restart);
DEFINE_FAKE_VALUE_FUNC(uint32_t, esp_get_free_heap_size);
DEFINE_FAKE_VALUE_FUNC(const char*, esp_get_idf_version);
DEFINE_FAKE_VOID_FUNC(esp_rom_delay_us, uint32_t);

DEFINE_FAKE_VOID_FUNC(vTaskDelay, TickType_t);
DEFINE_FAKE_VALUE_FUNC(TickType_t, xTaskGetTickCount);
DEFINE_FAKE_VALUE_FUNC(BaseType_t, xTaskCreate, TaskFunction_t, const char*, uint32_t, void*, UBaseType_t,
                       TaskHandle_t*);
DEFINE_FAKE_VALUE_FUNC(EventGroupHandle_t, xEventGroupCreate);
DEFINE_FAKE_VALUE_FUNC(EventBits_t, xEventGroupSetBits, EventGroupHandle_t, EventBits_t);
DEFINE_FAKE_VALUE_FUNC(EventBits_t, xEventGroupWaitBits, EventGroupHandle_t, EventBits_t, BaseType_t, BaseType_t,
                       TickType_t);

DEFINE_FAKE_VALUE_FUNC(esp_err_t, esp_event_loop_create_default);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, esp_event_post, esp_event_base_t, int32_t, const void*, size_t, TickType_t);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, esp_event_handler_instance_register, esp_event_base_t, int32_t,
                       esp_event_handler_t, void*, esp_event_handler_instance_t*);

DEFINE_FAKE_VALUE_FUNC(esp_err_t, nvs_flash_init);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, nvs_flash_erase);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, nvs_flash_init_partition, const char*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, nvs_flash_erase_partition, const char*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, nvs_open_from_partition, const char*, const char*, nvs_open_mode_t,
                       nvs_handle_t*);
DEFINE_FAKE_VOID_FUNC(nvs_close, nvs_handle_t);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, nvs_get_str, nvs_handle_t, const char*, char*, size_t*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, nvs_set_str, nvs_handle_t, const char*, const char*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, nvs_get_blob, nvs_handle_t, const char*, void*, size_t*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, nvs_set_blob, nvs_handle_t, const char*, const void*, size_t);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, nvs_commit, nvs_handle_t);

DEFINE_FAKE_VALUE_FUNC(int, gpio_get_level, gpio_num_t);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, uart_set_pin, uart_port_t, int, int, int, int);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, uart_set_mode, uart_port_t, uart_mode_t);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, i2c_master_probe, i2c_master_bus_handle_t, uint16_t, int);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, i2c_master_bus_add_device, i2c_master_bus_handle_t, const i2c_device_config_t*,
                       i2c_master_dev_handle_t*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, i2c_master_transmit, i2c_master_dev_handle_t, const uint8_t*, size_t, int);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, i2c_master_transmit_receive, i2c_master_dev_handle_t, const uint8_t*, size_t,
                       uint8_t*, size_t, int);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, adc_oneshot_config_channel, adc_oneshot_unit_handle_t, adc_channel_t,
                       const adc_oneshot_chan_cfg_t*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, adc_oneshot_read, adc_oneshot_unit_handle_t, adc_channel_t, int*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, adc_cali_raw_to_voltage, adc_cali_handle_t, int, int*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, adc_cali_create_scheme_curve_fitting, const adc_cali_curve_fitting_config_t*,
                       adc_cali_handle_t*);

DEFINE_FAKE_VALUE_FUNC(esp_err_t, esp_board_manager_init);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, esp_board_manager_get_periph_handle, const char*, void**);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, esp_board_manager_get_periph_config, const char*, void**);

DEFINE_FAKE_VALUE_FUNC(esp_err_t, esp_netif_init);
DEFINE_FAKE_VALUE_FUNC(esp_netif_t*, esp_netif_create_default_wifi_sta);
DEFINE_FAKE_VALUE_FUNC(esp_netif_t*, esp_netif_create_default_wifi_ap);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, esp_netif_dhcps_stop, esp_netif_t*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, esp_netif_dhcps_start, esp_netif_t*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, esp_netif_set_ip_info, esp_netif_t*, const esp_netif_ip_info_t*);
DEFINE_FAKE_VALUE_FUNC(int, ip4addr_aton, const char*, ip4_addr_t*);

DEFINE_FAKE_VALUE_FUNC(esp_err_t, esp_wifi_init, const wifi_init_config_t*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, esp_wifi_set_mode, wifi_mode_t);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, esp_wifi_set_config, wifi_interface_t, wifi_config_t*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, esp_wifi_start);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, esp_wifi_connect);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, esp_read_mac, uint8_t*, esp_mac_type_t);

DEFINE_FAKE_VALUE_FUNC(const char*, esp_sntp_getservername, uint8_t);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, esp_netif_sntp_init, const esp_sntp_config_t*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, esp_netif_sntp_start);

DEFINE_FAKE_VALUE_FUNC(esp_err_t, httpd_start, httpd_handle_t*, const httpd_config_t*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, httpd_stop, httpd_handle_t);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, httpd_register_uri_handler, httpd_handle_t, const httpd_uri_t*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, httpd_resp_send, httpd_req_t*, const char*, ssize_t);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, httpd_resp_send_chunk, httpd_req_t*, const char*, ssize_t);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, httpd_resp_set_type, httpd_req_t*, const char*);
DEFINE_FAKE_VALUE_FUNC(int, httpd_req_recv, httpd_req_t*, char*, size_t);

// ------------------------------------------------------------------------------------------------
// real functions of the stubs
// ------------------------------------------------------------------------------------------------
extern "C" const char* esp_err_to_name(esp_err_t code) {
    switch (code) {
        case ESP_OK: return "ESP_OK";
        case ESP_FAIL: return "ESP_FAIL";
        case ESP_ERR_NO_MEM: return "ESP_ERR_NO_MEM";
        case ESP_ERR_INVALID_ARG: return "ESP_ERR_INVALID_ARG";
        case ESP_ERR_INVALID_STATE: return "ESP_ERR_INVALID_STATE";
        case ESP_ERR_INVALID_SIZE: return "ESP_ERR_INVALID_SIZE";
        case ESP_ERR_NOT_FOUND: return "ESP_ERR_NOT_FOUND";
        case ESP_ERR_NOT_SUPPORTED: return "ESP_ERR_NOT_SUPPORTED";
        case ESP_ERR_TIMEOUT: return "ESP_ERR_TIMEOUT";
        case ESP_ERR_INVALID_RESPONSE: return "ESP_ERR_INVALID_RESPONSE";
        case ESP_ERR_INVALID_CRC: return "ESP_ERR_INVALID_CRC";
        case ESP_ERR_NVS_NOT_FOUND: return "ESP_ERR_NVS_NOT_FOUND";
        case ESP_ERR_NVS_INVALID_LENGTH: return "ESP_ERR_NVS_INVALID_LENGTH";
        case ESP_ERR_NVS_NO_FREE_PAGES: return "ESP_ERR_NVS_NO_FREE_PAGES";
        case ESP_ERR_NVS_NEW_VERSION_FOUND: return "ESP_ERR_NVS_NEW_VERSION_FOUND";
        default: return "UNKNOWN ERROR";
    }
}

extern "C" void ut_esp_error_check_failed(esp_err_t rc, const char*, int, const char* expression) {
    throw ut::EspErrorCheck{rc, expression};
}

extern "C" void ut_config_assert_failed(const char*, int, const char* expression) {
    throw ut::AssertFailed{expression};
}

extern "C" void ut_log(char level, const char* tag, const char* format, ...) {
    char text[512];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    ut::logs.push_back({level, tag ? tag : "", text});
}

namespace ut {

TickType_t ticks = 0;
unsigned delayCallsBeforeExit = 0;
std::vector<LogLine> logs;
NvsSim nvs;
BoardSim board;
std::vector<PostedEvent> posted;

bool logged(const std::string& text, char level) {
    for (const auto& line : logs) {
        if ((level == 0 || line.level == level) && line.text.find(text) != std::string::npos) return true;
    }
    return false;
}

// ------------------------------------------------------------------------------------------------
// default custom fakes
// ------------------------------------------------------------------------------------------------
static void vTaskDelayDefault(TickType_t delay) {
    ticks += delay;
    if (delayCallsBeforeExit != 0 && vTaskDelay_fake.call_count >= delayCallsBeforeExit) {
        throw LoopExit{};
    }
}

static TickType_t xTaskGetTickCountDefault() { return ticks; }

static esp_err_t esp_event_post_default(esp_event_base_t base, int32_t id, const void* data, size_t size,
                                        TickType_t) {
    PostedEvent event{base ? base : "", id, size, {}, {}};
    if (data && size >= sizeof(EventData)) {
        std::memcpy(&event.header, data, sizeof(EventData));
        if (event.header.data && event.header.size) {
            const auto* p = static_cast<const uint8_t*>(event.header.data);
            event.payload.assign(p, p + event.header.size);
        }
    }
    posted.push_back(std::move(event));
    return ESP_OK;
}

static esp_err_t nvsOpenDefault(const char*, const char*, nvs_open_mode_t, nvs_handle_t* out) {
    if (nvs.openResult != ESP_OK) return nvs.openResult;
    *out = nvs.nextHandle;
    ++nvs.opened;
    return ESP_OK;
}

static void nvsCloseDefault(nvs_handle_t) { ++nvs.closed; }

static esp_err_t nvsCommitDefault(nvs_handle_t) {
    ++nvs.commits;
    return ESP_OK;
}

static esp_err_t nvsGetStrDefault(nvs_handle_t, const char* key, char* out, size_t* length) {
    auto it = nvs.strings.find(key);
    if (it == nvs.strings.end()) return ESP_ERR_NVS_NOT_FOUND;
    const size_t required = it->second.size() + 1;
    if (out == nullptr) {
        *length = required;
        return ESP_OK;
    }
    if (*length < required) return ESP_ERR_NVS_INVALID_LENGTH;
    std::memcpy(out, it->second.c_str(), required);
    *length = required;
    return ESP_OK;
}

static esp_err_t nvsSetStrDefault(nvs_handle_t, const char* key, const char* value) {
    nvs.strings[key] = value;
    return ESP_OK;
}

static esp_err_t nvsGetBlobDefault(nvs_handle_t, const char* key, void* out, size_t* length) {
    auto it = nvs.blobs.find(key);
    if (it == nvs.blobs.end()) return ESP_ERR_NVS_NOT_FOUND;
    const size_t required = it->second.size();
    if (out == nullptr) {
        *length = required;
        return ESP_OK;
    }
    if (*length < required) return ESP_ERR_NVS_INVALID_LENGTH;
    std::memcpy(out, it->second.data(), required);
    *length = required;
    return ESP_OK;
}

static esp_err_t nvsSetBlobDefault(nvs_handle_t, const char* key, const void* value, size_t length) {
    nvs.blobs[key].assign(static_cast<const uint8_t*>(value), static_cast<const uint8_t*>(value) + length);
    return ESP_OK;
}

static esp_err_t boardHandleDefault(const char* name, void** out) {
    auto it = board.handles.find(name);
    if (it == board.handles.end()) return ESP_ERR_NOT_FOUND;
    *out = it->second;
    return ESP_OK;
}

static esp_err_t boardConfigDefault(const char* name, void** out) {
    auto it = board.configs.find(name);
    if (it == board.configs.end()) return ESP_ERR_NOT_FOUND;
    *out = it->second;
    return ESP_OK;
}

static int ip4addrAtonDefault(const char* cp, ip4_addr_t* addr) {
    in_addr parsed{};
    if (inet_pton(AF_INET, cp, &parsed) != 1) return 0;
    addr->addr = parsed.s_addr; // network order, as lwIP
    return 1;
}

void resetAll() {
    RESET_FAKE(esp_restart);
    RESET_FAKE(esp_get_free_heap_size);
    RESET_FAKE(esp_get_idf_version);
    RESET_FAKE(esp_rom_delay_us);
    RESET_FAKE(vTaskDelay);
    RESET_FAKE(xTaskGetTickCount);
    RESET_FAKE(xTaskCreate);
    RESET_FAKE(xEventGroupCreate);
    RESET_FAKE(xEventGroupSetBits);
    RESET_FAKE(xEventGroupWaitBits);
    RESET_FAKE(esp_event_loop_create_default);
    RESET_FAKE(esp_event_post);
    RESET_FAKE(esp_event_handler_instance_register);
    RESET_FAKE(nvs_flash_init);
    RESET_FAKE(nvs_flash_erase);
    RESET_FAKE(nvs_flash_init_partition);
    RESET_FAKE(nvs_flash_erase_partition);
    RESET_FAKE(nvs_open_from_partition);
    RESET_FAKE(nvs_close);
    RESET_FAKE(nvs_get_str);
    RESET_FAKE(nvs_set_str);
    RESET_FAKE(nvs_get_blob);
    RESET_FAKE(nvs_set_blob);
    RESET_FAKE(nvs_commit);
    RESET_FAKE(gpio_get_level);
    RESET_FAKE(uart_set_pin);
    RESET_FAKE(uart_set_mode);
    RESET_FAKE(i2c_master_probe);
    RESET_FAKE(i2c_master_bus_add_device);
    RESET_FAKE(i2c_master_transmit);
    RESET_FAKE(i2c_master_transmit_receive);
    RESET_FAKE(adc_oneshot_config_channel);
    RESET_FAKE(adc_oneshot_read);
    RESET_FAKE(adc_cali_raw_to_voltage);
    RESET_FAKE(adc_cali_create_scheme_curve_fitting);
    RESET_FAKE(esp_board_manager_init);
    RESET_FAKE(esp_board_manager_get_periph_handle);
    RESET_FAKE(esp_board_manager_get_periph_config);
    RESET_FAKE(esp_netif_init);
    RESET_FAKE(esp_netif_create_default_wifi_sta);
    RESET_FAKE(esp_netif_create_default_wifi_ap);
    RESET_FAKE(esp_netif_dhcps_stop);
    RESET_FAKE(esp_netif_dhcps_start);
    RESET_FAKE(esp_netif_set_ip_info);
    RESET_FAKE(ip4addr_aton);
    RESET_FAKE(esp_wifi_init);
    RESET_FAKE(esp_wifi_set_mode);
    RESET_FAKE(esp_wifi_set_config);
    RESET_FAKE(esp_wifi_start);
    RESET_FAKE(esp_wifi_connect);
    RESET_FAKE(esp_read_mac);
    RESET_FAKE(esp_sntp_getservername);
    RESET_FAKE(esp_netif_sntp_init);
    RESET_FAKE(esp_netif_sntp_start);
    RESET_FAKE(httpd_start);
    RESET_FAKE(httpd_stop);
    RESET_FAKE(httpd_register_uri_handler);
    RESET_FAKE(httpd_resp_send);
    RESET_FAKE(httpd_resp_send_chunk);
    RESET_FAKE(httpd_resp_set_type);
    RESET_FAKE(httpd_req_recv);
    FFF_RESET_HISTORY();

    ticks = 0;
    delayCallsBeforeExit = 0;
    logs.clear();
    nvs = NvsSim{};
    board = BoardSim{};
    posted.clear();

    vTaskDelay_fake.custom_fake = vTaskDelayDefault;
    xTaskGetTickCount_fake.custom_fake = xTaskGetTickCountDefault;
    xTaskCreate_fake.return_val = pdPASS;
    xEventGroupCreate_fake.return_val = reinterpret_cast<EventGroupHandle_t>(0x1);
    esp_event_post_fake.custom_fake = esp_event_post_default;
    nvs_open_from_partition_fake.custom_fake = nvsOpenDefault;
    nvs_close_fake.custom_fake = nvsCloseDefault;
    nvs_commit_fake.custom_fake = nvsCommitDefault;
    nvs_get_str_fake.custom_fake = nvsGetStrDefault;
    nvs_set_str_fake.custom_fake = nvsSetStrDefault;
    nvs_get_blob_fake.custom_fake = nvsGetBlobDefault;
    nvs_set_blob_fake.custom_fake = nvsSetBlobDefault;
    esp_board_manager_get_periph_handle_fake.custom_fake = boardHandleDefault;
    esp_board_manager_get_periph_config_fake.custom_fake = boardConfigDefault;
    ip4addr_aton_fake.custom_fake = ip4addrAtonDefault;
    esp_get_idf_version_fake.return_val = "v6.1-ut";
}

} // namespace ut
