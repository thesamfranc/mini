#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    const char *state;
    char origin[128];
    char ip[32];
    bool enabled, configured, busy, failed;
} jetkvm_netbird_info_t;

void jetkvm_netbird_load(void);
void jetkvm_netbird_info(jetkvm_netbird_info_t *info);
bool jetkvm_netbird_request(const char *action, const char *url, const char *key);
void jetkvm_netbird_start(void);
bool jetkvm_netbird_address(uint8_t ipv4[4]);
uint8_t jetkvm_netbird_status(bool online);
