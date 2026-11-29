// Host stub of espressif/esp-modbus esp_modbus_master.h: only what hmodbus.cpp uses.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "driver/uart.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { MB_RTU = 0, MB_ASCII = 1, MB_TCP = 2 } mb_comm_mode_t;
typedef enum { MB_PARITY_NONE = 0, MB_PARITY_ODD = 1, MB_PARITY_EVEN = 2 } mb_parity_t;
typedef enum { MB_PARAM_HOLDING = 0, MB_PARAM_INPUT, MB_PARAM_COIL, MB_PARAM_DISCRETE } mb_param_type_t;
typedef enum { PARAM_TYPE_U8 = 0, PARAM_TYPE_U16 = 1, PARAM_TYPE_U32 = 2, PARAM_TYPE_FLOAT = 3 } mb_descr_type_t;
typedef enum { PAR_PERMS_READ = 1 << 0, PAR_PERMS_WRITE = 1 << 1 } mb_param_perms_t;

typedef union {
    struct {
        int opt1;
        int opt2;
        int opt3;
    };
} mb_parameter_opt_t;

typedef struct {
    uint16_t cid;
    const char* param_key;
    const char* param_units;
    uint8_t mb_slave_addr;
    mb_param_type_t mb_param_type;
    uint16_t mb_reg_start;
    uint16_t mb_size;
    uint32_t param_offset;
    mb_descr_type_t param_type;
    size_t param_size;
    mb_parameter_opt_t param_opts;
    mb_param_perms_t access;
} mb_parameter_descriptor_t;

typedef struct {
    mb_comm_mode_t mode;
    uart_port_t port;
    uint8_t uid;
    uint32_t response_tout_ms;
    uint32_t baudrate;
    uart_word_length_t data_bits;
    uart_stop_bits_t stop_bits;
    mb_parity_t parity;
} mb_serial_opts_t;

typedef union {
    mb_serial_opts_t ser_opts;
} mb_communication_info_t;

typedef struct {
    uint8_t slave_addr;
    uint8_t command;
    uint16_t reg_start;
    uint16_t reg_size;
} mb_param_request_t;

esp_err_t mbc_master_create_serial(mb_communication_info_t* config, void** ctx);
esp_err_t mbc_master_start(void* ctx);
esp_err_t mbc_master_set_descriptor(void* ctx, const mb_parameter_descriptor_t* descriptor,
                                    const uint16_t num_elements);
esp_err_t mbc_master_send_request(void* ctx, mb_param_request_t* request, void* data_ptr);

#ifdef __cplusplus
}
#endif
