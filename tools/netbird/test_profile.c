#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "netbird_lite.h"
#include "nbl_netmap.h"

#define MAX_PEERS 4
#define CONFIG_NBL_MTU 1280
#define ESP_OK 0
#define ESP_LOGI(...)
#define ESP_LOGE(...)
#define ESP_LOGW(...)
#define st_publish()
#define set_err(...)
#undef strlcpy
#define strlcpy(dst, src, cap) snprintf(dst, cap, "%s", src)

typedef struct { bool used; char key[45]; uint32_t ip4; } peer_t;
static struct {
    bool restart, acl_pending, have_serial, ip_set, synced;
    uint64_t serial;
    uint32_t my_ip;
    int my_prefix;
    nbl_status_t st;
    peer_t peers[MAX_PEERS];
} C;
static bool admitted;
static int mtu;
void jetkvm_netbird_admit(bool ready, uint32_t ip) { admitted = ready && ip; }
static int nbl_wg_set_ip(uint32_t ip, int prefix, int value)
{
    assert(ip && prefix == 16);
    mtu = value;
    return ESP_OK;
}
static void acl_apply(const nbl_acl_rule_t *rules, int n) { (void)rules; C.st.acl_rules = n; }
#define peer_remove(p) ((p)->used = false)
#define peer_readd(p, ip) ((p)->ip4 = (ip))
#define peer_by_key(key) false
#define peer_add(p) ((void)(p))

typedef int httpd_req_t;
typedef struct { int handler; } httpd_uri_t;
enum { api_handler = 1 };
#define httpd_req_to_sockfd(req) (*(req))
#define jetkvm_access_socket_through_vpn(fd) ((fd) == 1)

#include "profile.inc"

int main(void)
{
    for (httpd_req_t tunnel = 0; tunnel <= 1; tunnel++) {
        assert(jetkvm_netbird_route(&tunnel, &(httpd_uri_t){api_handler}) == tunnel);
        assert(jetkvm_netbird_route(&tunnel, &(httpd_uri_t){0}) == !tunnel);
    }
    nbl_netmap_t map = {.has_peer_config = true, .address = "100.80.0.2/16",
                        .peers_total = 1, .fw_total = 1, .n_rules = 1, .serial = 5};
    apply_map(&map);
    assert(admitted && mtu == 1280 && C.st.acl_rules == 1);
    map.mtu = 1360;
    apply_map(&map);
    assert(admitted && mtu == 1360 && C.st.mtu == mtu);
    map.mtu = 1500;
    map.peers_total = MAX_PEERS + 1;
    apply_map(&map);
    assert(!admitted && mtu == 1280 && C.st.map_peers == 5 && !C.st.acl_rules);
    map.peers_total = 1;
    map.fw_truncated = 1;
    apply_map(&map);
    assert(!admitted && !C.st.acl_rules);
    map.fw_truncated = 0;
    map.serial--;
    apply_map(&map);
    assert(!admitted);
    map.serial += 2;
    apply_map(&map);
    assert(admitted && C.st.acl_rules == 1);
    set_state(NBL_RETRY_WAIT);
    assert(!admitted);
}
