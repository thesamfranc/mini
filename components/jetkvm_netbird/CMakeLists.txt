idf_component_register(SRCS "netbird.c" "route.c" "policy.c" "../jetkvm_tailscale/tunnel_input.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "../jetkvm_screen/include"
    PRIV_REQUIRES jetkvm_time_sync netbird_lite jetkvm_usb_debugging esp_netif esp_hal_usb
                  esp_system lwip nvs_flash freertos)

if(NOT CMAKE_BUILD_EARLY_EXPANSION AND NOT CONFIG_LWIP_ESP_NETIF_CLIENT_DATA)
    message(FATAL_ERROR "NetBird requires ESP-NETIF client data for raw tunnel interfaces")
endif()
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-Wl,--wrap=etharp_output" "-Wl,-u,__wrap_etharp_output"
    "-Wl,--wrap=ip4_route_src_hook" "-Wl,-u,__wrap_ip4_route_src_hook"
    "-Wl,--wrap=ip4_input" "-Wl,-u,__wrap_ip4_input")
