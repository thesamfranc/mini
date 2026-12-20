#pragma once

typedef enum {
    JETKVM_NB_HIDDEN,
    JETKVM_NB_OFFLINE,
    JETKVM_NB_CONNECTING,
    JETKVM_NB_CONNECTED,
    JETKVM_NB_ERROR,
    JETKVM_NB_DEGRADED,
} jetkvm_netbird_status_t;
