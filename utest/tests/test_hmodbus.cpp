// components/hmodbus: the .cpp is included to reset its static master_handle between tests.
#include <algorithm>
#include "ut_mocks.h"
#include "modbus_mocks.h"
#include "hmodbus.cpp"

namespace {

void* const kMaster = reinterpret_cast<void*>(0xB0B);
periph_gpio_handle_t gTx{GPIO_NUM_16}, gRx{GPIO_NUM_17}, gDe{GPIO_NUM_5};
mb_communication_info_t gComm;
uint8_t gAnswer[2 * HMODBUS_MAX_REGISTERS];
mb_param_request_t gRequest;

esp_err_t createSerial(mb_communication_info_t* comm, void** ctx) {
    gComm = *comm;
    *ctx = kMaster;
    return ESP_OK;
}

esp_err_t sendRequest(void*, mb_param_request_t* request, void* data) {
    gRequest = *request;
    std::memcpy(data, gAnswer, 2u * request->reg_size);
    return ESP_OK;
}

class HmodbusTest : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        ut::resetModbusMocks();
        master_handle = nullptr;
        gComm = {};
        gRequest = {};
        std::memset(gAnswer, 0, sizeof(gAnswer));
        ut::board.handles["gpio_rs485_tx"] = &gTx;
        ut::board.handles["gpio_rs485_rx"] = &gRx;
        ut::board.handles["gpio_485de_led"] = &gDe;
        mbc_master_create_serial_fake.custom_fake = createSerial;
        mbc_master_send_request_fake.custom_fake = sendRequest;
    }
};

} // namespace

using HmodbusSmoke = HmodbusTest;
using HmodbusDeep = HmodbusTest;

TEST_F(HmodbusSmoke, InitStartsMaster) {
    EXPECT_EQ(init_modbus(), ESP_OK);
    EXPECT_EQ(mbc_master_start_fake.call_count, 1u);
    EXPECT_EQ(master_handle, kMaster);
}

TEST_F(HmodbusSmoke, ReadRegistersBigEndian) {
    ASSERT_EQ(init_modbus(), ESP_OK);
    gAnswer[0] = 0x12;
    gAnswer[1] = 0x34;
    gAnswer[2] = 0xAB;
    gAnswer[3] = 0xCD;
    uint16_t out[2] = {};
    EXPECT_EQ(modbus_read_registers(1, ReadInputRegisters, 3, 2, out), ESP_OK);
    EXPECT_EQ(out[0], 0x1234);
    EXPECT_EQ(out[1], 0xABCD);
}

TEST_F(HmodbusDeep, InitSerialSettings) {
    ASSERT_EQ(init_modbus(), ESP_OK);
    EXPECT_EQ(gComm.ser_opts.port, UART_NUM_1); // RS485_UART_Port of hardware/boards/firebeetle2_c6.cmake
    EXPECT_EQ(gComm.ser_opts.mode, MB_RTU);
    EXPECT_EQ(gComm.ser_opts.baudrate, 9600u);
    EXPECT_EQ(gComm.ser_opts.parity, MB_PARITY_NONE);
    EXPECT_EQ(gComm.ser_opts.response_tout_ms, 200u);
    EXPECT_EQ(gComm.ser_opts.data_bits, UART_DATA_8_BITS);
    EXPECT_EQ(gComm.ser_opts.stop_bits, UART_STOP_BITS_1);
}

TEST_F(HmodbusDeep, InitPinsFromBoardManager) {
    ASSERT_EQ(init_modbus(), ESP_OK);
    EXPECT_EQ(uart_set_pin_fake.arg0_val, UART_NUM_1);
    EXPECT_EQ(uart_set_pin_fake.arg1_val, GPIO_NUM_16);
    EXPECT_EQ(uart_set_pin_fake.arg2_val, GPIO_NUM_17);
    EXPECT_EQ(uart_set_pin_fake.arg3_val, GPIO_NUM_5);
    EXPECT_EQ(uart_set_pin_fake.arg4_val, UART_PIN_NO_CHANGE);
    EXPECT_EQ(uart_set_mode_fake.arg1_val, UART_MODE_RS485_HALF_DUPLEX);
}

TEST_F(HmodbusDeep, InitSetsOnePlaceholderDescriptor) {
    ASSERT_EQ(init_modbus(), ESP_OK);
    EXPECT_EQ(mbc_master_set_descriptor_fake.arg0_val, kMaster);
    EXPECT_EQ(mbc_master_set_descriptor_fake.arg2_val, 1u);
    EXPECT_STREQ(mbc_master_set_descriptor_fake.arg1_val[0].param_key, "placeholder");
}

TEST_F(HmodbusDeep, InitCallOrder) {
    ASSERT_EQ(init_modbus(), ESP_OK);
    EXPECT_LT(ut::callPos(mbc_master_create_serial), ut::callPos(uart_set_pin));
    EXPECT_LT(ut::callPos(uart_set_pin), ut::callPos(mbc_master_set_descriptor));
    EXPECT_LT(ut::callPos(mbc_master_set_descriptor), ut::callPos(uart_set_mode));
    EXPECT_LT(ut::callPos(uart_set_mode), ut::callPos(mbc_master_start));
    EXPECT_NE(ut::callPos(mbc_master_start), SIZE_MAX);
}

TEST_F(HmodbusDeep, InitCreateFailure) {
    mbc_master_create_serial_fake.custom_fake = nullptr;
    mbc_master_create_serial_fake.return_val = ESP_ERR_NO_MEM;
    EXPECT_EQ(init_modbus(), ESP_ERR_NO_MEM);
    EXPECT_EQ(uart_set_pin_fake.call_count, 0u);
}

TEST_F(HmodbusDeep, InitCreateOkButNoHandle) {
    mbc_master_create_serial_fake.custom_fake = nullptr; // returns ESP_OK, leaves the handle nullptr
    EXPECT_EQ(init_modbus(), ESP_ERR_INVALID_STATE);
}

TEST_F(HmodbusDeep, InitStepFailuresAreReturned) {
    uart_set_pin_fake.return_val = ESP_ERR_INVALID_ARG;
    EXPECT_EQ(init_modbus(), ESP_ERR_INVALID_ARG);
    EXPECT_EQ(mbc_master_set_descriptor_fake.call_count, 0u);

    SetUp();
    mbc_master_set_descriptor_fake.return_val = ESP_ERR_INVALID_SIZE;
    EXPECT_EQ(init_modbus(), ESP_ERR_INVALID_SIZE);
    EXPECT_EQ(uart_set_mode_fake.call_count, 0u);

    SetUp();
    uart_set_mode_fake.return_val = ESP_FAIL;
    EXPECT_EQ(init_modbus(), ESP_FAIL);
    EXPECT_EQ(mbc_master_start_fake.call_count, 0u);

    SetUp();
    mbc_master_start_fake.return_val = ESP_ERR_INVALID_STATE;
    EXPECT_EQ(init_modbus(), ESP_ERR_INVALID_STATE);
}

TEST_F(HmodbusDeep, InitMissingBoardPinAborts) {
    ut::board.handles.erase("gpio_rs485_rx");
    try {
        init_modbus();
        FAIL() << "ESP_ERROR_CHECK did not fire";
    } catch (const ut::EspErrorCheck& e) {
        EXPECT_EQ(e.rc, ESP_ERR_NOT_FOUND);
    }
}

TEST_F(HmodbusDeep, ReadBeforeInitIsInvalidState) {
    uint16_t out[1];
    EXPECT_EQ(modbus_read_registers(1, ReadInputRegisters, 1, 1, out), ESP_ERR_INVALID_STATE);
    EXPECT_EQ(mbc_master_send_request_fake.call_count, 0u);
}

TEST_F(HmodbusDeep, ReadArgumentChecks) {
    ASSERT_EQ(init_modbus(), ESP_OK);
    uint16_t out[HMODBUS_MAX_REGISTERS + 1];
    EXPECT_EQ(modbus_read_registers(1, ReadInputRegisters, 1, 1, nullptr), ESP_ERR_INVALID_ARG);
    EXPECT_EQ(modbus_read_registers(1, ReadInputRegisters, 1, 0, out), ESP_ERR_INVALID_ARG);
    EXPECT_EQ(modbus_read_registers(1, ReadInputRegisters, 1, HMODBUS_MAX_REGISTERS + 1, out), ESP_ERR_INVALID_ARG);
    EXPECT_EQ(modbus_read_registers(1, ReadInputRegisters, 1, HMODBUS_MAX_REGISTERS, out), ESP_OK);
    EXPECT_EQ(mbc_master_send_request_fake.call_count, 1u);
}

TEST_F(HmodbusDeep, ReadRequestFields) {
    ASSERT_EQ(init_modbus(), ESP_OK);
    uint16_t out[3];
    ASSERT_EQ(modbus_read_registers(7, ReadHoldingRegisters, 0x0102, 3, out), ESP_OK);
    EXPECT_EQ(gRequest.slave_addr, 7);
    EXPECT_EQ(gRequest.command, 0x03);
    EXPECT_EQ(gRequest.reg_start, 0x0102);
    EXPECT_EQ(gRequest.reg_size, 3);
}

TEST_F(HmodbusDeep, ReadErrorPassedThroughOutputUntouched) {
    ASSERT_EQ(init_modbus(), ESP_OK);
    mbc_master_send_request_fake.custom_fake = nullptr;
    mbc_master_send_request_fake.return_val = ESP_ERR_TIMEOUT;
    uint16_t out[1] = {0xBEEF};
    EXPECT_EQ(modbus_read_registers(1, ReadInputRegisters, 1, 1, out), ESP_ERR_TIMEOUT);
    EXPECT_EQ(out[0], 0xBEEF);
}
