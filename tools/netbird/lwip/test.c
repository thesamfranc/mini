#include "lwip/ip4.h"
#include "lwip/etharp.h"
#include "nbl_acl.h"
#include <assert.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
struct netif lan, s_netif, *netif_list, *netif_default;
static ip4_addr_t peer;
static struct {
    uint32_t local_ip;
} s_acl;
static nbl_acl_rule_t s_rules[] = {{.proto = 17, .p0 = 53, .p1 = 53, .outbound = true}};
static unsigned s_nrules = 1, time_s, lan_count, sent, s_acl_drop;
static atomic_bool s_enforce = true;
static bool s_netif_ready = true, synced, connected;
struct slot_arg {
    int slot, err;
};
#define count(x) (++*(x))
#define now_s() time_s
#define local_udp_listener(port) false
#define wireguardif_peer_is_up(...) (connected ? ERR_OK : ERR_CONN)
bool jetkvm_netbird_packet(void) { return synced; }
bool nbl_mapped_peer(uint32_t ip, bool wake) { return ip == peer.addr; }
err_t s_wg_output(struct netif *n, struct pbuf *p, const ip4_addr_t *dst) {
    if (!connected)
        return ERR_CONN;
    assert(n == &s_netif && ip4_addr_eq(dst, &peer) && p->tot_len == 28);
    ++sent;
    return ERR_OK;
}
#include "send.inc"
struct netif *__real_ip4_route_src_hook(const ip4_addr_t *a, const ip4_addr_t *b) { return NULL; }
err_t __real_etharp_output(struct netif *n, struct pbuf *p, const ip4_addr_t *d) {
    ++lan_count;
    return ERR_OK;
}
err_t __wrap_etharp_output(struct netif *, struct pbuf *, const ip4_addr_t *);
int main(void) {
    ip4_addr_t wan, local;
    IP4_ADDR(&wan, 192, 168, 0, 1);
    IP4_ADDR(&local, 100, 80, 0, 2);
    IP4_ADDR(&peer, 100, 80, 0, 1);
    IP4_ADDR(&lan.ip_addr, 192, 168, 0, 2);
    IP4_ADDR(&lan.netmask, 255, 255, 255, 0);
    lan.flags = NETIF_FLAG_UP | NETIF_FLAG_LINK_UP | NETIF_FLAG_BROADCAST;
    netif_list = netif_default = &lan;
    lan.output = __wrap_etharp_output;
    struct pbuf *p = pbuf_alloc(PBUF_RAW, 28, PBUF_RAM);
    unsigned char b[28] = {0x45, 0, 0, 28, 0, 0, 0, 0, 64, 17};
    b[20] = 110;
    b[23] = 53;
    b[25] = 8;
    memcpy(b + 16, &peer.addr, 4);
    memcpy(b + 12, &lan.ip_addr.addr, 4);
    assert(pbuf_take(p, b, 28) == ERR_OK);
    assert(ip4_route(&peer) == &lan && lan.output(&lan, p, &peer) == ERR_RTE && !lan_count);
    assert(ip4_route(&wan) == &lan && lan.output(&lan, p, &wan) == ERR_OK && lan_count == 1);
    s_netif.name[0] = 'w';
    s_netif.name[1] = 'g';
    s_netif.ip_addr = local;
    s_netif.flags = NETIF_FLAG_UP;
    s_netif.mtu = 1280;
    s_netif.output = wg_output;
    IP4_ADDR(&s_netif.netmask, 255, 255, 0, 0);
    lan.next = &s_netif;
    s_acl.local_ip = local.addr;
    memcpy(b + 12, &local.addr, 4);
    assert(pbuf_take(p, b, 28) == ERR_OK);
    assert(ip4_route(&peer) == &s_netif && ip4_route_src(&local, &wan) == &s_netif);
    assert(lan.output(&lan, p, &wan) == ERR_RTE && lan_count == 1);
    assert(wg_output(&s_netif, p, &peer) == ERR_RTE);
    synced = true;
    assert(wg_output(&s_netif, p, &peer) == ERR_OK && !sent && !flows.entries[0].proto);
    struct slot_arg x = {0};
    up_cb(&x);
    assert(!sent && x.err == ERR_CONN);
    connected = true;
    up_cb(&x);
    assert(sent == 1 && flows.entries[0].proto == 17);
    connected = false;
    assert(wg_output(&s_netif, p, &peer) == ERR_OK);
    s_nrules = 0;
    connected = true;
    up_cb(&x);
    assert(sent == 1 && lan_count == 1);
    pbuf_free(p);
    puts("PASS: lwIP route, WLAN guard, offline denial, lazy retry, release and revocation");
}
