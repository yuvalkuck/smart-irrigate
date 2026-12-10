idf_component_register(SRCS "entrypoint.c"
        REQUIRES esp_driver_uart esp_driver_i2c esp_partition spi_flash
        nvs_flash app_update esp_psram
                    INCLUDE_DIRS ".")
