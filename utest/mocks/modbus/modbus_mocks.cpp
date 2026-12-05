#include "modbus_mocks.h"

DEFINE_FAKE_VALUE_FUNC(esp_err_t, mbc_master_create_serial, mb_communication_info_t*, void**);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, mbc_master_start, void*);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, mbc_master_set_descriptor, void*, const mb_parameter_descriptor_t*, uint16_t);
DEFINE_FAKE_VALUE_FUNC(esp_err_t, mbc_master_send_request, void*, mb_param_request_t*, void*);

namespace ut {
void resetModbusMocks() {
    RESET_FAKE(mbc_master_create_serial);
    RESET_FAKE(mbc_master_start);
    RESET_FAKE(mbc_master_set_descriptor);
    RESET_FAKE(mbc_master_send_request);
}
} // namespace ut
