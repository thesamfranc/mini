#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    VPN_LOADING, VPN_NETBIRD, VPN_TAILSCALE, VPN_OFF_NETBIRD, VPN_OFF_TAILSCALE, VPN_UNAVAILABLE
} jetkvm_vpn_mode_t;

const char *jetkvm_vpn_selection(void);
bool jetkvm_vpn_select(const char *current, const char *target);
bool jetkvm_vpn_restart_allowed(void);
void jetkvm_vpn_load(void);
jetkvm_vpn_mode_t jetkvm_vpn_mode(void);
bool jetkvm_vpn_save_toggle(jetkvm_vpn_mode_t provider);
uint8_t jetkvm_vpn_status(bool online);
