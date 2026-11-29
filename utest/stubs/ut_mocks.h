// fff fakes of the ESP-IDF API (stubs/), the host simulations behind them, and the test fixture.
// Third-party libraries (mqtt, modbus, onewire, ...) have their own mock library in mocks/<lib>/: a test that
// uses one links it, includes its <lib>_mocks.h and calls ut::reset<Lib>Mocks() in its fixture.
// Definitions: ut_mocks.cpp. Every test fixture derives from UtTest, which calls ut::resetAll().
#pragma once
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include "fff.h"

#include "sdkconfig.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "esp_event.h"
#include "common_event.h"
#include "nvs_flash.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "driver/i2c_master.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_board_manager_includes.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_sntp.h"
#include "esp_wifi.h"
#include "esp_mac.h"
#include "esp_http_server.h"
#include "lwip/ip4_addr.h"

// esp_system / esp_rom
DECLARE_FAKE_VOID_FUNC(esp_restart);
DECLARE_FAKE_VALUE_FUNC(uint32_t, esp_get_free_heap_size);
DECLARE_FAKE_VALUE_FUNC(const char*, esp_get_idf_version);
DECLARE_FAKE_VOID_FUNC(esp_rom_delay_us, uint32_t);

// FreeRTOS
DECLARE_FAKE_VOID_FUNC(vTaskDelay, TickType_t);
DECLARE_FAKE_VALUE_FUNC(TickType_t, xTaskGetTickCount);
DECLARE_FAKE_VALUE_FUNC(BaseType_t, xTaskCreate, TaskFunction_t, const char*, uint32_t, void*, UBaseType_t,
                        TaskHandle_t*);
DECLARE_FAKE_VALUE_FUNC(EventGroupHandle_t, xEventGroupCreate);
DECLARE_FAKE_VALUE_FUNC(EventBits_t, xEventGroupSetBits, EventGroupHandle_t, EventBits_t);
DECLARE_FAKE_VALUE_FUNC(EventBits_t, xEventGroupWaitBits, EventGroupHandle_t, EventBits_t, BaseType_t, BaseType_t,
                        TickType_t);

// esp_event
DECLARE_FAKE_VALUE_FUNC(esp_err_t, esp_event_loop_create_default);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, esp_event_post, esp_event_base_t, int32_t, const void*, size_t, TickType_t);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, esp_event_handler_instance_register, esp_event_base_t, int32_t,
                        esp_event_handler_t, void*, esp_event_handler_instance_t*);

// nvs_flash
DECLARE_FAKE_VALUE_FUNC(esp_err_t, nvs_flash_init);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, nvs_flash_erase);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, nvs_flash_init_partition, const char*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, nvs_flash_erase_partition, const char*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, nvs_open_from_partition, const char*, const char*, nvs_open_mode_t,
                        nvs_handle_t*);
DECLARE_FAKE_VOID_FUNC(nvs_close, nvs_handle_t);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, nvs_get_str, nvs_handle_t, const char*, char*, size_t*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, nvs_set_str, nvs_handle_t, const char*, const char*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, nvs_get_blob, nvs_handle_t, const char*, void*, size_t*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, nvs_set_blob, nvs_handle_t, const char*, const void*, size_t);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, nvs_commit, nvs_handle_t);

// drivers
DECLARE_FAKE_VALUE_FUNC(int, gpio_get_level, gpio_num_t);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, uart_set_pin, uart_port_t, int, int, int, int);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, uart_set_mode, uart_port_t, uart_mode_t);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, i2c_master_probe, i2c_master_bus_handle_t, uint16_t, int);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, i2c_master_bus_add_device, i2c_master_bus_handle_t, const i2c_device_config_t*,
                        i2c_master_dev_handle_t*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, i2c_master_transmit, i2c_master_dev_handle_t, const uint8_t*, size_t, int);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, i2c_master_transmit_receive, i2c_master_dev_handle_t, const uint8_t*, size_t,
                        uint8_t*, size_t, int);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, adc_oneshot_config_channel, adc_oneshot_unit_handle_t, adc_channel_t,
                        const adc_oneshot_chan_cfg_t*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, adc_oneshot_read, adc_oneshot_unit_handle_t, adc_channel_t, int*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, adc_cali_raw_to_voltage, adc_cali_handle_t, int, int*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, adc_cali_create_scheme_curve_fitting, const adc_cali_curve_fitting_config_t*,
                        adc_cali_handle_t*);

// ESP Board Manager
DECLARE_FAKE_VALUE_FUNC(esp_err_t, esp_board_manager_init);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, esp_board_manager_get_periph_handle, const char*, void**);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, esp_board_manager_get_periph_config, const char*, void**);

// esp_netif / lwip
DECLARE_FAKE_VALUE_FUNC(esp_err_t, esp_netif_init);
DECLARE_FAKE_VALUE_FUNC(esp_netif_t*, esp_netif_create_default_wifi_sta);
DECLARE_FAKE_VALUE_FUNC(esp_netif_t*, esp_netif_create_default_wifi_ap);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, esp_netif_dhcps_stop, esp_netif_t*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, esp_netif_dhcps_start, esp_netif_t*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, esp_netif_set_ip_info, esp_netif_t*, const esp_netif_ip_info_t*);
DECLARE_FAKE_VALUE_FUNC(int, ip4addr_aton, const char*, ip4_addr_t*);

// esp_wifi / esp_mac
DECLARE_FAKE_VALUE_FUNC(esp_err_t, esp_wifi_init, const wifi_init_config_t*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, esp_wifi_set_mode, wifi_mode_t);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, esp_wifi_set_config, wifi_interface_t, wifi_config_t*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, esp_wifi_start);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, esp_wifi_connect);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, esp_read_mac, uint8_t*, esp_mac_type_t);

// SNTP
DECLARE_FAKE_VALUE_FUNC(const char*, esp_sntp_getservername, uint8_t);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, esp_netif_sntp_init, const esp_sntp_config_t*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, esp_netif_sntp_start);

// esp_http_server
DECLARE_FAKE_VALUE_FUNC(esp_err_t, httpd_start, httpd_handle_t*, const httpd_config_t*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, httpd_stop, httpd_handle_t);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, httpd_register_uri_handler, httpd_handle_t, const httpd_uri_t*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, httpd_resp_send, httpd_req_t*, const char*, ssize_t);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, httpd_resp_send_chunk, httpd_req_t*, const char*, ssize_t);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, httpd_resp_set_type, httpd_req_t*, const char*);
DECLARE_FAKE_VALUE_FUNC(int, httpd_req_recv, httpd_req_t*, char*, size_t);

namespace ut {

// thrown by a mock to leave an infinite [[noreturn]] loop; catch it in the test
struct LoopExit {};
// thrown by ESP_ERROR_CHECK (stubs/esp_err.h) instead of abort()
struct EspErrorCheck {
    esp_err_t rc;
    std::string expression;
};
// thrown by configASSERT (stubs/freertos/FreeRTOS.h)
struct AssertFailed {
    std::string expression;
};

// mock clock: vTaskDelay adds its ticks, xTaskGetTickCount returns it
extern TickType_t ticks;
// vTaskDelay throws LoopExit on this call number, 0 = never
extern unsigned delayCallsBeforeExit;

// every ESP_LOGx line
struct LogLine {
    char level;
    std::string tag;
    std::string text;
};
extern std::vector<LogLine> logs;
// true when a recorded line contains `text` (and has `level`, when level is not 0)
bool logged(const std::string& text, char level = 0);

// NVS simulation behind the nvs_* fakes: string and blob keys, as typed entries of the real NVS
struct NvsSim {
    std::map<std::string, std::string> strings;
    std::map<std::string, std::vector<uint8_t>> blobs;
    esp_err_t openResult = ESP_OK; // returned by nvs_open_from_partition
    nvs_handle_t nextHandle = 1;   // handle given by a successful open
    int opened = 0;
    int closed = 0;
    int commits = 0;

    template <typename T>
    void setBlob(const std::string& key, T value) {
        blobs[key].assign(reinterpret_cast<const uint8_t*>(&value), reinterpret_cast<const uint8_t*>(&value) + sizeof(T));
    }

    template <typename T>
    T blob(const std::string& key) const {
        T value{};
        auto it = blobs.find(key);
        if (it != blobs.end() && it->second.size() == sizeof(T)) {
            std::memcpy(&value, it->second.data(), sizeof(T));
        }
        return value;
    }
};
extern NvsSim nvs;

// ESP Board Manager simulation: peripheral name -> handle / config pointer. Unknown name: ESP_ERR_NOT_FOUND.
struct BoardSim {
    std::map<std::string, void*> handles;
    std::map<std::string, void*> configs;
};
extern BoardSim board;

// copy of every esp_event_post (the posted data is a stack object of the caller).
// All COMMON_BASE_EVENTS carry an EventData (common_event.h): when the posted size is at least
// sizeof(EventData), `header` is that struct and `payload` the header.size bytes it points to.
// Only sizeof(EventData) bytes are read at the posted address, whatever the posted size says.
struct PostedEvent {
    std::string base;
    int32_t id;
    size_t size;      // event_data_size as passed
    EventData header; // zero when size < sizeof(EventData)
    std::vector<uint8_t> payload;
};
extern std::vector<PostedEvent> posted;

// position of the first call of fake `fn` in fff.call_history, SIZE_MAX when not called
template <typename F>
size_t callPos(F* fn) {
    const auto target = reinterpret_cast<fff_function_t>(fn);
    for (unsigned i = 0; i < fff.call_history_idx; ++i) {
        if (fff.call_history[i] == target) return i;
    }
    return SIZE_MAX;
}

// RESET_FAKE on every fake, clears the recorders and simulations, installs the default custom fakes
void resetAll();

} // namespace ut

class UtTest : public ::testing::Test {
protected:
    void SetUp() override { ut::resetAll(); }
};
