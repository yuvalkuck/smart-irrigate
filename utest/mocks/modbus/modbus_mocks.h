// fff fakes of espressif/esp-modbus. Reset with ut::resetModbusMocks() in the test fixture.
#pragma once
#include "fff.h"
#include "esp_modbus_master.h"

DECLARE_FAKE_VALUE_FUNC(esp_err_t, mbc_master_create_serial, mb_communication_info_t*, void**);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, mbc_master_start, void*);
// the real `const uint16_t` parameter: top-level const is not part of the signature, fff cannot store it
DECLARE_FAKE_VALUE_FUNC(esp_err_t, mbc_master_set_descriptor, void*, const mb_parameter_descriptor_t*, uint16_t);
DECLARE_FAKE_VALUE_FUNC(esp_err_t, mbc_master_send_request, void*, mb_param_request_t*, void*);

namespace ut {
void resetModbusMocks();
}
