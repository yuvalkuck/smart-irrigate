
#include "esp_err.h"
#include "logger.h"
#include "gpio_declaration.h"
#include "driver/i2c_master.h"
#include "driver/uart.h"
#include "esp_adc/adc_oneshot.h"
i2c_master_bus_handle_t lcd_i2c_bus = nullptr;
adc_oneshot_unit_handle_t keys_adc_handle = nullptr;

static constexpr auto TAG = "App:";

static void init_gpio() {
    // === 1. I2C bus of the LCD2004 backpack ===
    // The LCD device (address, LCD_I2C_Speed_Hz) is added on this bus by the display code.
    {
        i2c_master_bus_config_t i2c_config = {};
        i2c_config.i2c_port = LCD_I2C_Port;
        i2c_config.sda_io_num = LCD_I2C_SDA_Pin;
        i2c_config.scl_io_num = LCD_I2C_SCL_Pin;
        i2c_config.clk_source = I2C_CLK_SRC_DEFAULT;
        i2c_config.glitch_ignore_cnt = 7;
        // ASSUMPTION: internal pull-ups on; the README does not say whether U9 has 3.3 V side pull-ups.
        i2c_config.flags.enable_internal_pullup = true;
        ESP_ERROR_CHECK(i2c_new_master_bus(&i2c_config, &lcd_i2c_bus));
    }
    // === 2. UART link to CtrlUnit (ESP32-C6) ===
    uart_config_t uart_config = {};
    uart_config.baud_rate = LINK_UART_Baud;
    uart_config.data_bits = UART_DATA_8_BITS;
    uart_config.parity = UART_PARITY_DISABLE;
    uart_config.stop_bits = UART_STOP_BITS_1;
    uart_config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    uart_config.source_clk = UART_SCLK_DEFAULT;
    ESP_ERROR_CHECK(uart_driver_install(LINK_UART_Port, LINK_UART_RX_Buffer, 0, 0, nullptr, 0));
    ESP_ERROR_CHECK(uart_param_config(LINK_UART_Port, &uart_config));
    ESP_ERROR_CHECK(uart_set_pin(LINK_UART_Port, LINK_UART_TX_Pin, LINK_UART_RX_Pin,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_LOGI(TAG, "GPIO init done");
}

static void init_adc() {
    // === 2. Key panel: resistor ladder on ADC1 channel 3 (GPIO 4) ===
    adc_oneshot_unit_init_cfg_t adc_config = {};
    adc_config.unit_id = KEYS_ADC_Unit;
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&adc_config, &keys_adc_handle));
    adc_oneshot_chan_cfg_t chan_config = {};
    chan_config.atten = ADC_ATTEN_DB_12;          // 0..3.3 V range (no key = 3.30 V)
    chan_config.bitwidth = ADC_BITWIDTH_DEFAULT;
    ESP_ERROR_CHECK(adc_oneshot_config_channel(keys_adc_handle, KEYS_ADC_Channel, &chan_config));

    void *periph = nullptr;
}

extern  "C" void app_main(void) {
    METHODTRACE
    init_gpio();
    init_adc();
}
