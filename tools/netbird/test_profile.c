#include <assert.h>
#include <stdio.h>
#include <stdatomic.h>
#include "nbl_signal.pb.h"
#include "nbl_wire.h"
#include <string.h>
#include "netbird_lite.h"
#include "nbl_netmap.h"

#define MAX_PEERS 4
#define CONFIG_NBL_MTU 1280
#define ESP_OK 0
#define NBL_KEY_B64 44
#define RELAY_ADDR_CAP 160
#define ESP_LOGD(...)
#define ESP_LOGI(...)
#define ESP_LOGE(...)
#define ESP_LOGW(...)
#define st_publish()
#define set_err(...)
#undef strlcpy
#define strlcpy(dst, src, cap) snprintf(dst, cap, "%s", src)

typedef struct {
    bool used, lazy, up, wg_requested, need_answer, remote_known;
    char key[45], remote_relay[RELAY_ADDR_CAP];
    uint8_t shared[32];
    uint32_t ip4;
    int wg_slot, offers;
} peer_t;
static struct {
    bool restart, acl_pending, have_serial, ip_set, synced, lazy_enabled;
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
static int nbl_wg_add_peer(const char *key, uint32_t ip, int prefix, int tag)
{
    assert(key[0] && ip && prefix == 32 && tag == 1);
    return 0;
}
static int nbl_wg_forget(uint32_t ip) { assert(ip); return ESP_OK; }
static int nbl_wg_remove_peer(int slot) { assert(slot == 0); return ESP_OK; }
static bool authenticated;
#define nbl_box_open_inplace(box, len, shared) (authenticated ? (int)(len) - 40 : -1)
#define peer_add(p) ((void)(p))

typedef int httpd_req_t;
typedef struct { int handler; } httpd_uri_t;
enum { api_handler = 1 };
#define httpd_req_to_sockfd(req) (*(req))
#define jetkvm_access_socket_through_vpn(fd) ((fd) == 1)

#include "../../components/jetkvm_netbird/include/jetkvm_vpn.h"
static jetkvm_vpn_mode_t mode;
jetkvm_vpn_mode_t jetkvm_vpn_mode(void) { return mode; }
#include "profile.inc"

static void receive_signal(int type, bool trusted)
{
    uint8_t body[96] = {0}, env[160];
    size_t n = nbl_put_int(body, 40, 1, type);
    if (type != signalexchange_Body_Type_GO_IDLE)
        n = nbl_put_bytes(body, n, 8, "rels://relay.test:443", 21);
    size_t pos = nbl_put_bytes(env, 0, 2, C.peers[0].key, 44);
    pos = nbl_put_bytes(env, pos, 4, body, n);
    authenticated = trusted;
    sig_on_msg(NULL, env, pos);
}

static void test_lazy_peer(void)
{
    nbl_nm_peer_t np = {.ip4 = 1};
    peer_t *p = &C.peers[0];
    memset(p->key, 'A', 44);
    p->used = true;
    p->wg_slot = -1;
    C.lazy_enabled = true;
    peer_mode(p, &np);
    assert(p->lazy && p->wg_slot == -1 && active_tags == 0);
    receive_signal(signalexchange_Body_Type_ANSWER, true);
    receive_signal(signalexchange_Body_Type_OFFER, false);
    assert(p->wg_slot == -1 && !p->need_answer);
    receive_signal(signalexchange_Body_Type_OFFER, true);
    assert(p->wg_slot == 0 && p->need_answer && p->remote_known && active_tags == 1);
    peer_mode(p, &np);
    receive_signal(signalexchange_Body_Type_GO_IDLE, false);
    assert(active_tags == 1);
    receive_signal(signalexchange_Body_Type_GO_IDLE, true);
    assert(p->wg_slot == -1 && !p->need_answer && !p->remote_known && active_tags == 0);
    receive_signal(signalexchange_Body_Type_OFFER, true);
    assert(active_tags == 1 && p->need_answer);
    np.lazy_state = 2;
    peer_mode(p, &np);
    receive_signal(signalexchange_Body_Type_GO_IDLE, true);
    assert(!p->lazy && active_tags == 1);
    C.lazy_enabled = false;
    np.lazy_state = 1;
    peer_mode(p, &np);
    assert(p->lazy && !active_tags);
    memset(&C, 0, sizeof(C));
}

static void test_sync_response(void)
{
    /* Serialized with NetBird v0.82.0 management.proto, including a real port range. */
    static const uint8_t bytes[] = {
        0x2a, 0x74, 0x08, 0x0a, 0x12, 0x11, 0x0a, 0x0d, 0x31, 0x30, 0x30, 0x2e,
        0x38, 0x30, 0x2e, 0x30, 0x2e, 0x32, 0x2f, 0x31, 0x36, 0x30, 0x01, 0x1a,
        0x3f, 0x0a, 0x2c, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41,
        0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41,
        0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41,
        0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x3d, 0x12,
        0x0d, 0x31, 0x30, 0x30, 0x2e, 0x38, 0x30, 0x2e, 0x30, 0x2e, 0x31, 0x2f,
        0x33, 0x32, 0x30, 0x01, 0x32, 0x04, 0x20, 0xa6, 0xac, 0x01, 0x42, 0x16,
        0x0a, 0x0a, 0x31, 0x30, 0x30, 0x2e, 0x38, 0x30, 0x2e, 0x30, 0x2e, 0x31,
        0x20, 0x02, 0x32, 0x06, 0x12, 0x04, 0x08, 0x4f, 0x10, 0x51,
    };
    nbl_nm_peer_t peer;
    nbl_acl_rule_t rule;
    nbl_netmap_t map = {.peers = &peer, .max_peers = 1, .rules = &rule, .max_rules = 1};
    assert(nbl_netmap_decode(bytes, sizeof(bytes), &map) == 0);
    assert(map.lazy_enabled && map.n_peers == 1 && peer.lazy_state == 1);
    assert(map.forwarder_port == 22054 && map.n_rules == 1);
    for (int port = 78; port <= 82; port++) {
        assert(nbl_acl_match(&rule, 1, peer.ip4, 6, true, port) == (port >= 79 && port <= 81));
    }
}

int main(void)
{
    test_sync_response();
    test_lazy_peer();
    for (httpd_req_t tunnel = 0; tunnel <= 1; tunnel++) {
        mode = VPN_TAILSCALE;
        assert(jetkvm_netbird_route(&tunnel, &(httpd_uri_t){0}));
        assert(!jetkvm_netbird_route(&tunnel, &(httpd_uri_t){api_handler}));
        mode = VPN_NETBIRD;
        assert(jetkvm_netbird_route(&tunnel, &(httpd_uri_t){api_handler}) == tunnel);
        assert(jetkvm_netbird_route(&tunnel, &(httpd_uri_t){0}) == !tunnel);
    }
    nbl_nm_peer_t remote = {.key = "fixture", .lazy_state = 1};
    int prefix;
    assert(nbl_nm_parse_ip4("100.80.0.1/32", &remote.ip4, &prefix));
    C.peers[0].used = true;
    C.peers[0].wg_slot = -1;
    strcpy(C.peers[0].key, remote.key);
    nbl_netmap_t map = {.n_peers = 1, .peers = &remote, .has_peer_config = true, .address = "100.80.0.2/16",
                        .peers_total = 1, .fw_total = 1, .n_rules = 1, .serial = 5};
    apply_map(&map);
    assert(admitted && mtu == 1280 && C.st.acl_rules == 1);
    assert(nbl_mapped_peer(remote.ip4, true) && wake_tags == 1);
    assert(!nbl_mapped_peer(remote.ip4 + 1, true));
    map.n_rules = 0;
    apply_map(&map);
    assert(!admitted && !C.st.acl_rules);
    map.n_rules = 1;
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
    apply_peerconfig("10.0.0.1/8", 1280);
    assert(C.restart);
    set_state(NBL_RETRY_WAIT);
    assert(!admitted);
}
