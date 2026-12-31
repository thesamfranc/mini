#include "control_protocol_internal.h"
#include "jetkvm_netbird.h"
#include "jetkvm_netbird_status.h"
#include "jetkvm_vpn.h"
#include "policy.h"
#include "nvs.h"
#include <assert.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

static struct { char origin[128]; } config;
static atomic_int saved = ESP_ERR_NVS_NOT_FOUND;
static atomic_bool ready, busy, failed, removing;
static jetkvm_vpn_mode_t mode = VPN_TAILSCALE;
static bool updating, erase, toggled, storage_error;
static jetkvm_vpn_mode_t chosen;
static int reboots;
static uint8_t phase;
static void (*queued)(void *);
#define pdPASS 1
#define pdMS_TO_TICKS(t) (t)
#define vTaskDelay(t) ((void)(t))
#define vTaskDelete(t) ((void)(t))
#define xTaskCreate(fn, ...) (queued = fn, pdPASS)
#define explicit_bzero(p,n) ((void)memset(p, 0, n))
#define jetkvm_ota_side_download_begin(a,b) true
#define jetkvm_ota_side_download_end() ((void)0)
static bool jetkvm_ota_is_update_pending(void) { return updating; }
bool jetkvm_vpn_restart_allowed(void) { return true; }
jetkvm_vpn_mode_t jetkvm_vpn_mode(void) { return mode; }
bool jetkvm_vpn_save_toggle(jetkvm_vpn_mode_t m)
{
    chosen = m;
    toggled = true;
    return !storage_error;
}
static bool station_ready(void) { return true; }
static bool store(bool clear) { erase = clear; return !storage_error; }
static void esp_restart(void) { ++reboots; }
static int start(const char *key)
{
    assert(!strcmp(key, "test-setup-key-0001"));
    phase = JETKVM_NB_CONNECTING;
    return ESP_OK;
}
uint8_t jetkvm_netbird_status(bool online) { assert(online); return phase; }
bool jetkvm_netbird_address(uint8_t ip[4]) { memcpy(ip, (uint8_t[]){100,64,1,1}, 4); return true; }

typedef int esp_netif_t;
typedef struct { struct { uint32_t addr; } ip, netmask; } esp_netif_ip_info_t;
static esp_netif_t sta;
static esp_netif_ip_info_t wifi;
static esp_netif_t *esp_netif_get_handle_from_ifkey(const char *id)
{
    return !strcmp(id, "WIFI_STA_DEF") ? &sta : NULL;
}
static bool esp_netif_is_netif_up(esp_netif_t *s) { return s == &sta; }
static int esp_netif_get_ip_info(esp_netif_t *s, esp_netif_ip_info_t *out)
{
    assert(s == &sta);
    *out = wifi;
    return ESP_OK;
}

#include "web.inc"

static jetkvm_control_context_t ctx;
static cJSON *status(void)
{
    rpc_dispatch_result_t d = {0};
    assert(rpc_netbird_status(&ctx, NULL, &d) && d.result);
    return d.result;
}

static void select_mode(const char *current, const char *target, bool accept)
{
    rpc_dispatch_result_t d = {0};
    cJSON *params = cJSON_CreateObject();
    cJSON_AddStringToObject(params, "current", current);
    cJSON_AddStringToObject(params, "target", target);
    assert(rpc_vpn_select(&ctx, params, &d));
    assert(accept ? cJSON_IsTrue(d.result) : d.error_code == -32000);
    cJSON_Delete(params);
    cJSON_Delete(d.result);
}

static void change(const char *action, bool accept)
{
    rpc_dispatch_result_t d = {0};
    cJSON *params = cJSON_CreateObject();
    cJSON_AddStringToObject(params, "action", action);
    cJSON *key = NULL;
    if (!strcmp(action, "join")) {
        cJSON_AddStringToObject(params, "managementURL", "https://vpn.example.org");
        key = cJSON_AddStringToObject(params, "setupKey", "test-setup-key-0001");
    }
    assert(rpc_netbird_change(&ctx, params, &d));
    assert(accept ? cJSON_IsTrue(d.result) : d.error_code == -32000);
    if (key) assert(!key->valuestring[0]);
    cJSON_Delete(params);
    cJSON_Delete(d.result);
}

static void finish(void)
{
    assert(queued && busy);
    queued(NULL);
    queued = NULL;
    assert(!busy && !pending.key[0]);
}

int main(void)
{
    const uint8_t lan[] = {192, 168, 0, 9}, client[] = {192, 168, 0, 2}, vpn[] = {100, 64, 1, 1};
    assert(!jetkvm_access_on_wifi(lan, client));
    memcpy(&wifi.ip.addr, lan, 4);
    memcpy(&wifi.netmask.addr, (uint8_t[]){255, 255, 255, 0}, 4);
    assert(jetkvm_access_on_wifi(lan, client));
    assert(!jetkvm_access_on_wifi(NULL, client) && !jetkvm_access_on_wifi(lan, NULL));
    assert(!jetkvm_access_on_wifi(vpn, client) && !jetkvm_access_on_wifi(lan, vpn));

    for (int i = 0; i < 2; ++i) {
        ctx.local_password_session = ctx.session_remote = i;
        cJSON *s = status();
        assert(cJSON_GetArraySize(s) == 1 && cJSON_IsFalse(cJSON_GetObjectItem(s, "manageable")));
        cJSON_Delete(s);
        select_mode("tailscale", "netbird", false);
        change("connect", false);
        change("join", false);
        assert(!queued);
    }
    ctx.session_remote = false;
    change("join", false);
    change("forget", false);
    change("connect", true);
    change("connect", false);
    updating = true;
    finish();
    assert(failed && !toggled && !reboots);
    updating = false;
    change("connect", true);
    finish();
    assert(!failed && toggled && reboots == 1);
    mode = VPN_NETBIRD;
    change("join", false);
    ready = true;
    assert(!jetkvm_netbird_request("join", "http://example.org", "test-setup-key-0001"));
    assert(!jetkvm_netbird_request("join", "https://example.org", "bad"));
    storage_error = true;
    change("join", true);
    finish();
    assert(failed && saved == ESP_ERR_NVS_NOT_FOUND);
    storage_error = false;
    change("join", true);
    finish();
    assert(!failed && saved == ESP_OK && !erase);
    change("join", false);
    change("connect", false);
    const uint8_t phases[] = {JETKVM_NB_CONNECTING, JETKVM_NB_CONNECTED,
                              JETKVM_NB_DEGRADED, JETKVM_NB_ERROR};
    const char *names[] = {"Connecting", "Connected", "Degraded", "Error"};
    for (unsigned i = 0; i < sizeof(phases); ++i) {
        phase = phases[i];
        cJSON *s = status();
        assert(!strcmp(cJSON_GetObjectItem(s, "state")->valuestring, names[i]));
        assert(!strcmp(cJSON_GetObjectItem(s, "ip")->valuestring, i == 1 || i == 2 ? "100.64.1.1" : ""));
        assert(!cJSON_GetObjectItem(s, "setupKey"));
        cJSON_Delete(s);
    }
    change("disconnect", true);
    finish();
    assert(reboots == 2 && !erase && saved == ESP_OK);
    storage_error = true;
    change("forget", true);
    finish();
    assert(failed && !removing && reboots == 2);
    storage_error = false;
    change("forget", true);
    finish();
    assert(erase && removing && reboots == 3);
    removing = erase = false;
    select_mode("netbird", "netbird", false);
    select_mode("netbird", "invalid", false);
    select_mode("tailscale", "off", false);
    const struct {
        jetkvm_vpn_mode_t boot, toggle;
        const char *current, *target;
    } cases[] = {
        {VPN_NETBIRD, VPN_TAILSCALE, "netbird", "tailscale"},
        {VPN_TAILSCALE, VPN_NETBIRD, "tailscale", "netbird"},
        {VPN_NETBIRD, VPN_NETBIRD, "netbird", "off"},
        {VPN_TAILSCALE, VPN_TAILSCALE, "tailscale", "off"},
        {VPN_OFF_NETBIRD, VPN_TAILSCALE, "off", "tailscale"},
        {VPN_OFF_TAILSCALE, VPN_NETBIRD, "off", "netbird"},
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        mode = cases[i].boot;
        cJSON *s = status();
        assert(!strcmp(cJSON_GetObjectItem(s, "vpnMode")->valuestring, cases[i].current));
        cJSON_Delete(s);
        int before = reboots;
        select_mode(cases[i].current, cases[i].target, true);
        select_mode(cases[i].current, cases[i].target, false);
        finish();
        assert(!failed && !erase && saved == ESP_OK && chosen == cases[i].toggle && reboots == before + 1);
    }
    int before = reboots;
    storage_error = true;
    select_mode("off", "tailscale", true);
    finish();
    assert(failed && reboots == before);
    storage_error = false;
    updating = true;
    select_mode("off", "netbird", true);
    finish();
    assert(failed && reboots == before);
    mode = VPN_UNAVAILABLE;
    select_mode("unavailable", "tailscale", false);
    puts("NetBird web control and exclusive VPN selection: PASS");
}
