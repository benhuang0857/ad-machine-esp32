set(srcs "basic_freertos_smp_usage.c"
         "wifi_example.c"
         "wifi_config_server.c"
         "sdcard_example.c"
         "network_tools.c"
        )
idf_component_register(SRCS ${srcs}
                    INCLUDE_DIRS "."
                    PRIV_REQUIRES console esp_timer driver esp_wifi nvs_flash fatfs sdmmc esp_tinyusb esp_http_server)
