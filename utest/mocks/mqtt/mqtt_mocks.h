// fff fakes of the espressif/mqtt client. Reset with ut::resetMqttMocks() in the test fixture.
#pragma once
#include "fff.h"
#include "mqtt_client.h"

DECLARE_FAKE_VALUE_FUNC(esp_mqtt_client_handle_t, esp_mqtt_client_init, const esp_mqtt_client_config_t*);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, esp_mqtt_client_start, esp_mqtt_client_handle_t);
DECLARE_FAKE_VALUE_FUNC(int, esp_mqtt_client_subscribe_single, esp_mqtt_client_handle_t, const char*, int);
DECLARE_FAKE_VALUE_FUNC(int, esp_mqtt_client_publish, esp_mqtt_client_handle_t, const char*, const char*, int, int,
                        int);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, esp_mqtt_client_register_event, esp_mqtt_client_handle_t, esp_mqtt_event_id_t,
                        esp_event_handler_t, void*);

namespace ut {
void resetMqttMocks();
}
