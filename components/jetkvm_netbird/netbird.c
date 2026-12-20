#include "jetkvm_netbird.h"
#include "policy.h"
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
    uint8_t peer[4];
} enrollment_t;

static enrollment_t config;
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

bool jetkvm_netbird_packet(const uint8_t *h, size_t len)
{
    return atomic_load(&synced) && !atomic_load(&removing) &&
           nb_allowed(h, len, config.peer, CONFIG_WEBRTC_TRANSPORT_HTTP_PORT);
}

bool jetkvm_netbird_reply(const uint8_t *peer, uint16_t port)
{
    return atomic_load(&synced) && !atomic_load(&removing) &&
           port == CONFIG_WEBRTC_TRANSPORT_HTTP_PORT && !memcmp(peer, config.peer, 4);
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

static void reply(const char *msg)
{
    printf("NB1 %s\n", msg);
    fflush(stdout);
}

static void command(char *line, esp_err_t *saved, bool *attempted)
{
    if (!strcmp(line, "NB1 status")) {
        nbl_status_t s;
        nbl_get_status(&s);
        printf("NB1 saved=%d wifi=%d state=%d relay=%d peers=%d rules=%d ip=%s"
               " signal=%d visible=%d received=%d blocked=%d mtu=%d reconnects=%lu idle=%d dnsport=%d\n",
               *saved == ESP_OK, station_ready(), s.state, s.relay_up, s.peers_up,
               s.acl_rules, s.ip, s.signal_up, s.map_peers, s.map_rules, s.map_blocked,
               s.mtu, (unsigned long)s.relay_reconnects, s.idle_peers, s.forwarder_port);
        fflush(stdout);
    } else if (!strcmp(line, "NB1 forget")) {
        atomic_store(&removing, true);
        if (!store(true)) {
            reply("erase-error");
            return;
        }
        reply("removed");
        vTaskDelay(pdMS_TO_TICKS(250));
        esp_restart();
    } else if (!strncmp(line, "NB1 join ", 9)) {
        char *url = line + 9;
        char *peer = strchr(url, ' ');
        if (peer) *peer++ = 0;
        char *key = peer ? strchr(peer, ' ') : NULL;
        if (key) *key++ = 0;
        if (*saved != ESP_ERR_NVS_NOT_FOUND || *attempted || !station_ready() ||
            !key || !nb_origin(url) || !nb_key(key) ||
            inet_pton(AF_INET, peer, config.peer) != 1) {
            reply("refused");
            return;
        }
        strcpy(config.origin, url);
        if (!store(false)) {
            reply("storage-error");
            return;
        }
        *saved = ESP_OK;
        *attempted = true;
        reply(start(key) == ESP_OK ? "starting" : "start-error");
    }
}

static void worker(void *arg)
{
    esp_err_t saved = load();
    if (saved != ESP_ERR_NVS_NOT_FOUND)
        atomic_store(&startup, saved == ESP_OK ? JETKVM_NB_OFFLINE : JETKVM_NB_ERROR);
    bool attempted = false;
    bool usb = jetkvm_usb_debugging_active();
    char line[256];
    size_t used = 0;
    bool invalid = false;
    for (;;) {
        if (saved == ESP_OK && !attempted && station_ready()) {
            attempted = true;
            if (start(NULL) != ESP_OK && usb) reply("start-error");
        }
        if (!usb && (saved != ESP_OK || attempted)) vTaskDelete(NULL);
        if (usb && usb_serial_jtag_ll_rxfifo_data_available()) {
            uint8_t buf[64];
            int len = usb_serial_jtag_ll_read_rxfifo(buf, sizeof(buf));
            for (int i = 0; i < len; ++i) {
                if (buf[i] == '\n') {
                    line[used] = 0;
                    if (!invalid) command(line, &saved, &attempted);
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
