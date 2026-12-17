#ifndef AI_UNIT_GPIO_DECLARATION_H
#define AI_UNIT_GPIO_DECLARATION_H
// ESP32-S3 pins as wired on the mainboard (hardware/mainboard/README.md).

// LCD2004 I2C backpack
#define LCD_I2C_SDA_Pin     GPIO_NUM_8
#define LCD_I2C_SCL_Pin     GPIO_NUM_9
#define LCD_I2C_Port        I2C_NUM_0
#define LCD_I2C_Speed_Hz    100000      // ASSUMPTION: standard mode

// Key panel (resistor ladder)
#define KEYS_ADC_Pin        GPIO_NUM_4
#define KEYS_ADC_Unit       ADC_UNIT_1
#define KEYS_ADC_Channel    ADC_CHANNEL_3

// UART link to CtrlUnit (ESP32-C6)
#define LINK_UART_Port      UART_NUM_1
#define LINK_UART_TX_Pin    GPIO_NUM_17 // to ESP32-C6 GPIO 7
#define LINK_UART_RX_Pin    GPIO_NUM_18 // from ESP32-C6 GPIO 6
#define LINK_UART_Baud      115200      // ASSUMPTION: not decided (Q39)
#define LINK_UART_RX_Buffer 1024        // ASSUMPTION

#endif //AI_UNIT_GPIO_DECLARATION_H
