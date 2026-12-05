#include "mqtt_mocks.h"

DEFINE_FAKE_VALUE_FUNC(esp_mqtt_client_handle_t, esp_mqtt_client_init, const esp_mqtt_client_config_t*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, esp_mqtt_client_start, esp_mqtt_client_handle_t);
DEFINE_FAKE_VALUE_FUNC(int, esp_mqtt_client_subscribe_single, esp_mqtt_client_handle_t, const char*, int);
DEFINE_FAKE_VALUE_FUNC(int, esp_mqtt_client_publish, esp_mqtt_client_handle_t, const char*, const char*, int, int,
                       int);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, esp_mqtt_client_register_event, esp_mqtt_client_handle_t, esp_mqtt_event_id_t,
                       esp_event_handler_t, void*);

namespace ut {
void resetMqttMocks() {
    RESET_FAKE(esp_mqtt_client_init);
    RESET_FAKE(esp_mqtt_client_start);
    RESET_FAKE(esp_mqtt_client_subscribe_single);
    RESET_FAKE(esp_mqtt_client_publish);
    RESET_FAKE(esp_mqtt_client_register_event);
}
} // namespace ut
