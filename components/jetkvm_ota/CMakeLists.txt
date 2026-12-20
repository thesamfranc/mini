idf_component_register(
    SRCS "jetkvm_ota.c" "jetkvm_ota_core.c" "jetkvm_ota_rpc.c" "jetkvm_ota_semver.c"
         "jetkvm_ota_signature.c"
    INCLUDE_DIRS "include"
    REQUIRES app_update control_protocol espressif__cjson esp_http_client
             esp_partition esp_system esp_timer freertos heap mbedtls
             nvs_flash jetkvm_board_config jetkvm_device_state
             jetkvm_memory_policy jetkvm_time_sync
    # The OpenPGP check and its hashes (os_services_pgp.h), which the OS
    # Services update relay uses for the sender's packages.
    PRIV_REQUIRES jetkvm_os_services
)

# Bench builds only (see JETKVM_MOCK_CLOUD_JWKS_URL in the top-level
# CMakeLists.txt): an update from a stand-in update server is checked
# against the test release key.
if(JETKVM_MOCK_CLOUD_JWKS_URL)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE JETKVM_MOCK_CLOUD=1)
endif()

# The SKU marker is referenced by nothing, so tell the linker to keep it.
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u jetkvm_image_desc")

if(JETKVM_NETBIRD)
    if(JETKVM_MOCK_CLOUD_JWKS_URL)
        message(FATAL_ERROR "The NetBird build cannot trust a bench release key")
    endif()
    if(NOT "${JETKVM_OTA_OWNER_URL}" STREQUAL "")
        string(LENGTH "${JETKVM_OTA_OWNER_URL}" owner_length)
        if(NOT JETKVM_OTA_OWNER_FINGERPRINT OR owner_length GREATER 191 OR
           NOT JETKVM_OTA_OWNER_URL MATCHES "^https://[a-zA-Z0-9.-]+$" OR
           JETKVM_OTA_OWNER_URL STREQUAL "https://api.jetkvm.com")
            message(FATAL_ERROR "Owner auto-update needs a dedicated HTTPS origin and pinned fingerprint")
        endif()
        target_compile_definitions(${COMPONENT_LIB} PRIVATE JETKVM_OTA_OWNER_URL="${JETKVM_OTA_OWNER_URL}")
    endif()
    if(NOT "${JETKVM_OTA_OWNER_FINGERPRINT}" STREQUAL "")
        string(TOUPPER "${JETKVM_OTA_OWNER_FINGERPRINT}" root)
        string(LENGTH "${root}" digits)
        if(NOT digits EQUAL 40 OR NOT root MATCHES "^[0-9A-F]+$" OR
           root STREQUAL "95A08E7462C7E6157D8EEA2071E006566B35DE9E" OR
           root STREQUAL "AF5A36A993D828FEFE7C18C2D1B9856C26A79E95")
            message(FATAL_ERROR "Expected a distinct owner OpenPGP v4 primary fingerprint")
        endif()
        target_compile_definitions(${COMPONENT_LIB} PRIVATE JETKVM_OTA_OWNER_FINGERPRINT="${root}")
    endif()
endif()
