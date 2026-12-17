idf_component_register(SRCS "entrypoint.cpp"
        REQUIRES common
        PRIV_REQUIRES log esp_driver_uart esp_driver_i2c esp_partition spi_flash esp_adc
        nvs_flash app_update esp_psram
                    INCLUDE_DIRS ".")

target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu++20 -fno-exceptions -fno-rtti)