// Host stub of esp_netif_sntp.h. The config struct and default macros are copied from ESP-IDF v6.1.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"
#include "esp_netif.h"
#include "esp_sntp.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(servers_in_list, list_of_servers) \
    {                                                                            \
        .smooth_sync = false,                                                    \
        .server_from_dhcp = false,                                               \
        .wait_for_sync = true,                                                   \
        .start = true,                                                           \
        .sync_cb = NULL,                                                         \
        .renew_servers_after_new_IP = false,                                     \
        .ip_event_to_renew = IP_EVENT_STA_GOT_IP,                                \
        .index_of_first_server = 0,                                              \
        .num_of_servers = (servers_in_list),                                     \
        .servers = list_of_servers,                                              \
    }

#define ESP_NETIF_SNTP_DEFAULT_CONFIG(server) ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(1, {server})

typedef struct esp_sntp_config {
    bool smooth_sync;
    bool server_from_dhcp;
    bool wait_for_sync;
    bool start;
    esp_sntp_time_cb_t sync_cb;
    bool renew_servers_after_new_IP;
    ip_event_t ip_event_to_renew;
    size_t index_of_first_server;
    size_t num_of_servers;
    const char* servers[CONFIG_LWIP_SNTP_MAX_SERVERS];
} esp_sntp_config_t;

esp_err_t esp_netif_sntp_init(const esp_sntp_config_t* config);
esp_err_t esp_netif_sntp_start(void);

#ifdef __cplusplus
}
#endif
