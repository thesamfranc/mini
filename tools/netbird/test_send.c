#include "nbl_acl.h"
#include <assert.h>
#include <stdatomic.h>
#include <string.h>
#include <stdio.h>

#define CONFIG_NBL_MAX_PEERS 8
typedef struct { uint32_t addr; } ip4_addr_t;
typedef int err_t;
typedef uint16_t u16_t;
enum { ERR_OK, ERR_CONN, ERR_RTE, ERR_WOULDBLOCK, ERR_MEM, ERR_IF };
struct pbuf { uint8_t bytes[28]; u16_t tot_len; };
static struct netif { unsigned mtu; } s_netif = {1280};
struct slot_arg { int slot, err; };
static struct { uint32_t local_ip; } s_acl = {1};
static atomic_bool s_enforce = true;
static int s_acl_drop, result;
static bool s_netif_ready = true, oom;
static unsigned time_s, s_nrules = 1;
static nbl_acl_rule_t s_rules[] = {{.proto=17,.p0=53,.p1=53,.outbound=true}};
#define count(x) (++*(x))
#define now_s() time_s
#define local_udp_listener(port) false
#define ip4_addr_eq(a,b) ((a)->addr == (b)->addr)
#define wireguardif_peer_is_up(...) ERR_OK
#define s_wg_output(...) result
static u16_t pbuf_copy_partial(struct pbuf *p, void *b, size_t n, unsigned off)
{
    if (n > p->tot_len - off) n = p->tot_len - off;
    memcpy(b, p->bytes + off, n);
    return n;
}
static struct pbuf saved;
#define pbuf_clone(a,b,p) (oom ? NULL : (saved = *(p), &saved))
#define pbuf_free(p) assert((p) == &saved)
bool jetkvm_netbird_packet(void) { return true; }
bool nbl_mapped_peer(uint32_t ip, bool wake) { (void)wake; return ip == 2; }

#include "send.inc"

int main(void)
{
    struct slot_arg x = {0};
    ip4_addr_t dst = {2};
    struct pbuf p = {{0x45,0,0,28,0,0,0,0,64,17},28};
    memcpy(p.bytes+12, &s_acl.local_ip, 4);
    memcpy(p.bytes+16, &dst.addr, 4);
    p.bytes[20] = 100;
    p.bytes[23] = 53;
    p.bytes[25] = 8;
    result = ERR_IF;
    assert(wg_output(&s_netif,&p,&dst) == ERR_IF && !flows.entries[0].proto);
    result = ERR_CONN;
    oom = true;
    assert(wg_output(&s_netif,&p,&dst) == ERR_MEM && !flows.entries[0].proto);
    oom = false;
    assert(wg_output(&s_netif,&p,&dst) == ERR_OK && !flows.entries[0].proto);
    p.bytes[21]++;
    assert(wg_output(&s_netif,&p,&dst) == ERR_WOULDBLOCK && !flows.entries[0].proto);
    up_cb(&x);
    assert(!flows.entries[0].proto);
    result = ERR_OK;
    s_nrules = 0;
    up_cb(&x);
    assert(!flows.entries[0].proto);
    s_nrules = 1;
    result = ERR_CONN;
    assert(wg_output(&s_netif,&p,&dst) == ERR_OK);
    result = ERR_OK;
    time_s += 12;
    up_cb(&x);
    assert(!flows.entries[0].proto);
    result = ERR_RTE;
    assert(wg_output(&s_netif,&p,&dst) == ERR_OK);
    result = ERR_OK;
    up_cb(&x);
    assert(flows.entries[0].local_port == 25601);
    p.bytes[21]++;
    assert(wg_output(&s_netif,&p,&dst) == ERR_OK && flows.entries[1].local_port == 25602);
    puts("Send failure, queue, expiry, revocation and deferred return path passed");
}
