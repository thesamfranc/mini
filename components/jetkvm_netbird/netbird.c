#include "jetkvm_netbird.h"
#include "policy.h"
#include "jetkvm_vpn.h"
#include "jetkvm_ota.h"
#include "esp_ota_ops.h"
#include "jetkvm_netbird_status.h"

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include "esp_netif.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hal/usb_serial_jtag_ll.h"
#include "jetkvm_usb_debugging.h"
#include "jetkvm_time_sync.h"
#include "lwip/sockets.h"
#include "netbird_lite.h"
#include "nvs.h"
#include "sdkconfig.h"

#if !CONFIG_NBL_ACL_ENFORCE || !CONFIG_MBEDTLS_HAVE_TIME_DATE || !CONFIG_MBEDTLS_CERTIFICATE_BUNDLE || \
    !CONFIG_MBEDTLS_SSL_ALPN || !CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_CROSS_SIGNED_VERIFY
#error NetBird requires ACL enforcement and TLS certificate validation
#endif

typedef struct {
    char origin[128];
    uint8_t reserved[4]; /* Keep legacy enrollment length, ignore old controller bytes. */
} enrollment_t;

_Static_assert(sizeof(enrollment_t) == 132, "Enrollment layout changed");
static enrollment_t config;
static atomic_int saved = ESP_ERR_INVALID_STATE;
static atomic_bool busy, failed, ready;
static atomic_bool synced;
static _Atomic uint32_t overlay;
static atomic_bool removing;
static atomic_uchar startup = JETKVM_NB_HIDDEN;

uint8_t jetkvm_netbird_status(bool online)
{
    uint8_t phase = atomic_load(&startup);
    if (phase != JETKVM_NB_CONNECTING || atomic_load(&removing))
        return atomic_load(&removing) ? JETKVM_NB_HIDDEN : phase;
    nbl_status_t s;
    nbl_get_status(&s);
    if (s.state == NBL_FATAL) return JETKVM_NB_ERROR;
    if (!online || s.state == NBL_RETRY_WAIT) return JETKVM_NB_OFFLINE;
    if (s.state != NBL_SYNCED) return JETKVM_NB_CONNECTING;
    return atomic_load(&synced) && s.signal_up && s.relay_up
        ? JETKVM_NB_CONNECTED : JETKVM_NB_DEGRADED;
}

void jetkvm_netbird_admit(bool ready, uint32_t ip)
{
    if (ip) atomic_store(&overlay, ip);
    atomic_store(&synced, ready);
}

bool jetkvm_netbird_packet(void)
{
    return atomic_load(&synced) && !atomic_load(&removing);
}

bool jetkvm_netbird_address(uint8_t ipv4[4])
{
    uint32_t ip = atomic_load(&overlay);
    memcpy(ipv4, &ip, sizeof(ip));
    return ip != 0;
}

static bool station_ready(void)
{
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_ip_info_t ip;
    return netif && esp_netif_is_netif_up(netif) &&
           esp_netif_get_ip_info(netif, &ip) == ESP_OK && ip.ip.addr;
}

static esp_err_t load(void)
{
    nvs_handle_t nvs;
    esp_err_t err = nvs_open("nbl", NVS_READONLY, &nvs);
    if (err != ESP_OK) return err;
    size_t size = sizeof(config);
    err = nvs_get_blob(nvs, "mini", &config, &size);
    nvs_close(nvs);
    if (err == ESP_OK && (size != sizeof(config) || config.origin[127] ||
                          !nb_origin(config.origin))) return ESP_ERR_INVALID_STATE;
    return err;
}

static bool store(bool erase)
{
    nvs_handle_t nvs;
    if (nvs_open("nbl", NVS_READWRITE, &nvs) != ESP_OK) return false;
    esp_err_t err = erase ? nvs_erase_all(nvs) :
        nvs_set_blob(nvs, "mini", &config, sizeof(config));
    if (err == ESP_OK) err = nvs_commit(nvs);
    nvs_close(nvs);
    return err == ESP_OK;
}

static esp_err_t start(const char *key)
{
    (void)jetkvm_time_sync_wait(pdMS_TO_TICKS(2500));
    esp_err_t result = nbl_start(&(nbl_config_t){.management_url = config.origin,
                                    .setup_key = key, .hostname = "jetkvm-mini"});
    atomic_store(&startup, result == ESP_OK ? JETKVM_NB_CONNECTING : JETKVM_NB_ERROR);
    return result;
}

bool jetkvm_vpn_restart_allowed(void)
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    const esp_partition_t *boot = esp_ota_get_boot_partition();
    if (!running || !boot || running->address != boot->address) return false;
    esp_ota_img_states_t state;
    esp_err_t err = esp_ota_get_state_partition(running, &state);
    /* A USB bootstrap boots ota_0 with blank OTA data. */
    if (err == ESP_ERR_NOT_FOUND) return running->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_0;
    return err == ESP_OK && (state == ESP_OTA_IMG_VALID || state == ESP_OTA_IMG_UNDEFINED);
}

void jetkvm_netbird_load(void)
{
    saved = load();
    if (jetkvm_vpn_mode() == VPN_NETBIRD && saved != ESP_ERR_NVS_NOT_FOUND)
        startup = saved == ESP_OK ? JETKVM_NB_OFFLINE : JETKVM_NB_ERROR;
}

static bool join(const char *url, const char *key)
{
    if (saved != ESP_ERR_NVS_NOT_FOUND || !station_ready() ||
        !nb_origin(url) || !nb_key(key)) return false;
    strcpy(config.origin, url);
    if (!store(false)) return false;
    saved = ESP_OK;
    return start(key) == ESP_OK;
}

void jetkvm_netbird_info(jetkvm_netbird_info_t *info)
{
    *info = (jetkvm_netbird_info_t){
        .enabled = jetkvm_vpn_mode() == VPN_NETBIRD,
        .configured = saved != ESP_ERR_NVS_NOT_FOUND,
        .busy = busy,
        .failed = failed,
        .state = "Disconnected",
    };
    if (saved == ESP_OK) strcpy(info->origin, config.origin);
    if (!info->enabled) return;
    if (!info->configured) {
        info->state = "NeedsSetup";
        return;
    }
    switch (jetkvm_netbird_status(station_ready())) {
    case JETKVM_NB_CONNECTED: info->state = "Connected"; break;
    case JETKVM_NB_DEGRADED: info->state = "Degraded"; break;
    case JETKVM_NB_ERROR: info->state = "Error"; break;
    case JETKVM_NB_CONNECTING: info->state = "Connecting"; break;
    default: return;
    }
    uint8_t ip[4];
    if (jetkvm_netbird_address(ip) && (!strcmp(info->state, "Connected") ||
                                      !strcmp(info->state, "Degraded")))
        snprintf(info->ip, sizeof(info->ip), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
}

static struct {
    char url[128], key[64];
    bool forget;
    jetkvm_vpn_mode_t provider;
} pending;

static void web_change(void *unused)
{
    (void)unused;
    bool ok = false;
    if (jetkvm_ota_side_download_begin(NULL, NULL)) {
        if (!jetkvm_ota_is_update_pending() && jetkvm_vpn_restart_allowed()) {
            if (pending.key[0]) {
                ok = join(pending.url, pending.key);
            } else {
                if (pending.forget) {
                    removing = true;
                    ok = store(true);
                    if (!ok) removing = false;
                } else {
                    ok = jetkvm_vpn_save_toggle(pending.provider);
                }
                if (ok) {
                    vTaskDelay(pdMS_TO_TICKS(700));
                    esp_restart();
                }
            }
        }
        jetkvm_ota_side_download_end();
    }
    explicit_bzero(&pending, sizeof(pending));
    failed = !ok;
    busy = false;
    vTaskDelete(NULL);
}

static bool queue_change(void)
{
    failed = false;
    /* The peer task must not block on NVS writes or network startup. */
    if (xTaskCreate(web_change, "nb_web", 6144, NULL, 3, NULL) == pdPASS) return true;
    explicit_bzero(&pending, sizeof(pending));
    busy = false;
    return false;
}

const char *jetkvm_vpn_selection(void)
{
    switch (jetkvm_vpn_mode()) {
    case VPN_NETBIRD: return "netbird";
    case VPN_TAILSCALE: return "tailscale";
    case VPN_OFF_NETBIRD:
    case VPN_OFF_TAILSCALE: return "off";
    default: return "unavailable";
    }
}

bool jetkvm_vpn_select(const char *current, const char *target)
{
    jetkvm_vpn_mode_t mode = jetkvm_vpn_mode();
    if (!current || !target || strcmp(current, jetkvm_vpn_selection()) || !strcmp(current, target) ||
        mode == VPN_LOADING || mode == VPN_UNAVAILABLE || (mode == VPN_NETBIRD && !ready)) return false;

    jetkvm_vpn_mode_t provider;
    if (!strcmp(target, "netbird")) provider = VPN_NETBIRD;
    else if (!strcmp(target, "tailscale")) provider = VPN_TAILSCALE;
    else if (!strcmp(target, "off")) provider = mode;
    else return false;
    if (atomic_exchange(&busy, true)) return false;
    pending.provider = provider;
    return queue_change();
}

bool jetkvm_netbird_request(const char *action, const char *url, const char *key)
{
    const bool active = jetkvm_vpn_mode() == VPN_NETBIRD;
    const bool enroll = !strcmp(action, "join");
    const bool forget = !strcmp(action, "forget");
    if (jetkvm_vpn_mode() == VPN_LOADING || (active && !ready) ||
        (enroll && (!active || !url || !key || !nb_origin(url) || !nb_key(key))) ||
        (forget && !active) ||
        (!enroll && !forget && strcmp(action, active ? "disconnect" : "connect")) ||
        atomic_exchange(&busy, true)) return false;

    bool valid = (!enroll || (saved == ESP_ERR_NVS_NOT_FOUND && station_ready())) &&
                 (!forget || saved != ESP_ERR_NVS_NOT_FOUND);
    if (!valid) {
        busy = false;
        return false;
    }
    pending.provider = VPN_NETBIRD;
    pending.forget = forget;
    if (enroll) {
        strcpy(pending.url, url);
        strcpy(pending.key, key);
    }
    return queue_change();
}

static void reply(const char *msg)
{
    printf("NB1 %s\n", msg);
    fflush(stdout);
}

static void command(char *line)
{
    if (!strcmp(line, "NB1 status")) {
        nbl_status_t s;
        nbl_get_status(&s);
        printf("NB1 saved=%d wifi=%d state=%d relay=%d peers=%d rules=%d ip=%s"
               " signal=%d visible=%d received=%d blocked=%d mtu=%d reconnects=%lu idle=%d dnsport=%d\n",
               saved == ESP_OK, station_ready(), s.state, s.relay_up, s.peers_up,
               s.acl_rules, s.ip, s.signal_up, s.map_peers, s.map_rules, s.map_blocked,
               s.mtu, (unsigned long)s.relay_reconnects, s.idle_peers, s.forwarder_port);
        fflush(stdout);
    } else if (!strcmp(line, "NB1 forget")) {
        atomic_store(&removing, true);
        if (!store(true)) {
            removing = false;
            reply("erase-error");
            return;
        }
        reply("removed");
        vTaskDelay(pdMS_TO_TICKS(250));
        esp_restart();
    } else if (!strncmp(line, "NB1 join ", 9)) {
        char *url = line + 9;
        char *key = strchr(url, ' ');
        if (key) *key++ = 0;
        reply(key && join(url, key) ? "starting" : "refused");
    }
}

static void worker(void *arg)
{
    bool attempted = false;
    bool usb = jetkvm_usb_debugging_active();
    char line[256];
    size_t used = 0;
    bool invalid = false;
    for (;;) {
        if (!ready && saved == ESP_OK && !attempted && station_ready()) {
            attempted = true;
            if (start(NULL) != ESP_OK && usb) reply("start-error");
        }
        if (saved != ESP_OK || attempted) ready = true;
        if (!usb && ready) vTaskDelete(NULL);
        if (usb && usb_serial_jtag_ll_rxfifo_data_available()) {
            uint8_t buf[64];
            int len = usb_serial_jtag_ll_read_rxfifo(buf, sizeof(buf));
            for (int i = 0; i < len; ++i) {
                if (buf[i] == '\n') {
                    line[used] = 0;
                    if (!invalid && !atomic_exchange(&busy, true)) {
                        command(line);
                        busy = false;
                    } else if (!invalid) reply("refused");
                    explicit_bzero(line, sizeof(line));
                    used = 0;
                    invalid = false;
                } else if (buf[i] < 32 || buf[i] > 126 || used == sizeof(line) - 1) {
                    invalid = true;
                } else {
                    line[used++] = buf[i];
                }
            }
            explicit_bzero(buf, sizeof(buf));
        }
        vTaskDelay(pdMS_TO_TICKS(usb ? 25 : 1000));
    }
}

void jetkvm_netbird_start(void)
{
    if (xTaskCreate(worker, "nb_setup", 6144, NULL, 3, NULL) != pdPASS) {
        atomic_store(&startup, JETKVM_NB_ERROR);
        reply("worker-error");
    }
}
