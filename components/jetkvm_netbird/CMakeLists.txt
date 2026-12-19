idf_component_register(SRCS "netbird.c" "policy.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES netbird_lite jetkvm_usb_debugging esp_netif esp_hal_usb
                  esp_system lwip nvs_flash freertos)
