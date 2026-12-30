#include "jetkvm_vpn.h"
#include "nvs.h"
#include <stdatomic.h>

static atomic_uchar boot_mode;

jetkvm_vpn_mode_t jetkvm_vpn_mode(void)
{
    return atomic_load(&boot_mode);
}

void jetkvm_vpn_load(void)
{
    nvs_handle_t handle;
    uint8_t mode = VPN_UNAVAILABLE;
    esp_err_t err = nvs_open("jk_vpn", NVS_READONLY, &handle);
    /* 0.1.11 has no selector namespace. A missing key inside one is a fault. */
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        mode = VPN_NETBIRD;
    } else if (err == ESP_OK) {
        err = nvs_get_u8(handle, "mode_v1", &mode);
        nvs_close(handle);
        if (err != ESP_OK || mode < VPN_NETBIRD || mode > VPN_OFF_TAILSCALE)
            mode = VPN_UNAVAILABLE;
    }
    atomic_store(&boot_mode, mode);
}

bool jetkvm_vpn_save_toggle(jetkvm_vpn_mode_t provider)
{
    if (jetkvm_vpn_mode() == VPN_LOADING) return false;
    if (provider != VPN_NETBIRD && provider != VPN_TAILSCALE) return false;
    jetkvm_vpn_mode_t next = provider;
    if (provider == jetkvm_vpn_mode())
        next = provider == VPN_NETBIRD ? VPN_OFF_NETBIRD : VPN_OFF_TAILSCALE;

    nvs_handle_t handle;
    if (nvs_open("jk_vpn", NVS_READWRITE, &handle) != ESP_OK) return false;
    esp_err_t err = nvs_set_u8(handle, "mode_v1", next);
    if (err == ESP_OK) err = nvs_commit(handle);
    uint8_t stored = 0;
    if (err == ESP_OK) err = nvs_get_u8(handle, "mode_v1", &stored);
    nvs_close(handle);
    return err == ESP_OK && stored == next;
}
