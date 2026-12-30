#include "jetkvm_vpn.h"
#include "jetkvm_netbird_status.h"
#include "nvs.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t stored, pending;
static bool missing = true, missing_key, read_error, commit_error;
esp_err_t nvs_open(const char *name, nvs_open_mode_t mode, nvs_handle_t *handle)
{
    assert(!strcmp(name, "jk_vpn"));
    *handle = 1;
    return mode == NVS_READONLY && missing ? ESP_ERR_NVS_NOT_FOUND : ESP_OK;
}
void nvs_close(nvs_handle_t handle) { assert(handle == 1); }
esp_err_t nvs_get_u8(nvs_handle_t handle, const char *key, uint8_t *value)
{
    assert(handle == 1 && !strcmp(key, "mode_v1"));
    if (missing_key) return ESP_ERR_NVS_NOT_FOUND;
    *value = stored;
    return read_error ? ESP_FAIL : ESP_OK;
}
esp_err_t nvs_set_u8(nvs_handle_t handle, const char *key, uint8_t value)
{
    assert(handle == 1 && !strcmp(key, "mode_v1"));
    pending = value;
    return ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t handle)
{
    assert(handle == 1);
    if (commit_error) return ESP_FAIL;
    stored = pending;
    missing = false;
    return ESP_OK;
}

typedef struct {
    bool enabled, running;
    const char *backend_state, *ipv4, *health;
} jetkvm_tailscale_status_t;
static jetkvm_tailscale_status_t session = {true, false, "NeedsLogin", "", ""};
static bool get_status(jetkvm_tailscale_status_t *ts, void *ctx)
{
    assert(!ctx && jetkvm_vpn_mode() == VPN_TAILSCALE);
    *ts = session;
    return true;
}
static struct {
    bool (*get_status)(jetkvm_tailscale_status_t *, void *);
    void *ctx;
} s_tailscale_context = {get_status, NULL};
static uint8_t jetkvm_netbird_status(bool online)
{
    assert(jetkvm_vpn_mode() == VPN_NETBIRD);
    return online ? JETKVM_NB_CONNECTED : JETKVM_NB_OFFLINE;
}
typedef struct { int subtype; uint32_t address; } esp_partition_t;
typedef enum { ESP_OTA_IMG_NEW, ESP_OTA_IMG_PENDING_VERIFY, ESP_OTA_IMG_VALID,
               ESP_OTA_IMG_INVALID, ESP_OTA_IMG_ABORTED, ESP_OTA_IMG_UNDEFINED } esp_ota_img_states_t;
enum { ESP_ERR_NOT_FOUND = 0x105, ESP_PARTITION_SUBTYPE_APP_OTA_0 = 0x10 };
static esp_partition_t slot = {ESP_PARTITION_SUBTYPE_APP_OTA_0, 0x10000};
static esp_partition_t *boot = &slot;
static esp_ota_img_states_t image;
static esp_err_t ota_result;
static const esp_partition_t *esp_ota_get_running_partition(void) { return &slot; }
static const esp_partition_t *esp_ota_get_boot_partition(void) { return boot; }
static esp_err_t esp_ota_get_state_partition(const esp_partition_t *part, esp_ota_img_states_t *state)
{
    assert(part == &slot);
    *state = image;
    return ota_result;
}
#include "status.inc"

static void toggle(jetkvm_vpn_mode_t provider, jetkvm_vpn_mode_t expected)
{
    jetkvm_vpn_mode_t before = jetkvm_vpn_mode();
    assert(jetkvm_vpn_save_toggle(provider));
    assert(jetkvm_vpn_mode() == before);
    jetkvm_vpn_load();
    assert(jetkvm_vpn_mode() == expected);
}

int main(void)
{
    ota_result = ESP_ERR_NOT_FOUND;
    assert(jetkvm_vpn_restart_allowed());
    slot.subtype++;
    assert(!jetkvm_vpn_restart_allowed());
    ota_result = ESP_FAIL;
    assert(!jetkvm_vpn_restart_allowed());
    ota_result = ESP_OK;
    for (image = ESP_OTA_IMG_NEW; image <= ESP_OTA_IMG_UNDEFINED; image++)
        assert(jetkvm_vpn_restart_allowed() == (image == ESP_OTA_IMG_VALID || image == ESP_OTA_IMG_UNDEFINED));
    image = ESP_OTA_IMG_VALID;
    esp_partition_t next = {ESP_PARTITION_SUBTYPE_APP_OTA_0, 0x610000};
    boot = &next;
    assert(!jetkvm_vpn_restart_allowed());
    boot = NULL;
    assert(!jetkvm_vpn_restart_allowed());
    assert(jetkvm_vpn_status(true) == JETKVM_NB_HIDDEN);
    assert(!jetkvm_vpn_save_toggle(VPN_TAILSCALE));
    jetkvm_vpn_load();
    assert(jetkvm_vpn_status(true) == JETKVM_NB_CONNECTED);
    toggle(VPN_NETBIRD, VPN_OFF_NETBIRD);
    assert(jetkvm_vpn_status(true) == JETKVM_VPN_DISCONNECTED);
    toggle(VPN_TAILSCALE, VPN_TAILSCALE);
    assert(jetkvm_vpn_status(false) == JETKVM_NB_OFFLINE);
    assert(jetkvm_vpn_status(true) == JETKVM_VPN_LOGIN);
    session.backend_state = "Starting";
    assert(jetkvm_vpn_status(true) == JETKVM_NB_CONNECTING);
    session.backend_state = "Error";
    assert(jetkvm_vpn_status(true) == JETKVM_NB_ERROR);
    session = (jetkvm_tailscale_status_t){true, true, "Running", "100.80.1.2", ""};
    assert(jetkvm_vpn_status(true) == JETKVM_NB_CONNECTED);
    session.health = "Peer limit";
    assert(jetkvm_vpn_status(true) == JETKVM_NB_DEGRADED);
    toggle(VPN_TAILSCALE, VPN_OFF_TAILSCALE);
    jetkvm_vpn_load();
    assert(jetkvm_vpn_mode() == VPN_OFF_TAILSCALE);
    assert(jetkvm_vpn_status(true) == JETKVM_VPN_DISCONNECTED);
    toggle(VPN_NETBIRD, VPN_NETBIRD);
    toggle(VPN_TAILSCALE, VPN_TAILSCALE);
    toggle(VPN_NETBIRD, VPN_NETBIRD);
    assert(!jetkvm_vpn_save_toggle(VPN_OFF_NETBIRD));
    commit_error = true;
    assert(!jetkvm_vpn_save_toggle(VPN_TAILSCALE));
    assert(jetkvm_vpn_mode() == VPN_NETBIRD);
    read_error = true;
    jetkvm_vpn_load();
    assert(jetkvm_vpn_mode() == VPN_UNAVAILABLE);
    read_error = false;
    missing_key = true;
    jetkvm_vpn_load();
    assert(jetkvm_vpn_mode() == VPN_UNAVAILABLE);
    missing_key = false;
    stored = 250;
    jetkvm_vpn_load();
    assert(jetkvm_vpn_status(true) == JETKVM_NB_ERROR);
    puts("VPN selector, boot persistence and status passed");
}
