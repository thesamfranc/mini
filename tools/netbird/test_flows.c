#include "nbl_acl.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static nbl_flows_t state;
static nbl_acl_rule_t rules[8];
static uint32_t local = 1;
static uint32_t now = 60;
static bool listener = true;

static bool packet(bool out, uint32_t peer, unsigned proto, int lp, int rp, unsigned flags)
{
    uint8_t h[40] = {0x45};
    size_t size = proto == 6 ? 40 : 28;
    h[3] = (uint8_t)size;
    h[9] = proto;
    memcpy(h + 12, out ? &local : &peer, 4);
    memcpy(h + 16, out ? &peer : &local, 4);
    unsigned a = out ? lp : rp, b = out ? rp : lp;
    h[20] = a >> 8; h[21] = a;
    h[22] = b >> 8; h[23] = b;
    if (proto == 6) { h[32] = 0x50; h[33] = flags; }
    if (proto == 17) h[25] = 8;
    if (proto == 1) { h[20] = flags; h[21] = 0; h[25] = lp; }
    return nbl_flow_check(&state, rules, 8, local, h, size, size, out, now, listener);
}

int main(void)
{
    uint8_t h[4] = {0x45, 0, 0, 60};
    assert(nbl_ip_length(h, 4, 64) == 60);
    assert(!nbl_ip_length(h, 4, 59));
    h[3] = 40;
    assert(nbl_ip_length(h, 4, 48) == 40 && !nbl_ip_length(h, 4, 56));
    const unsigned syn = 2, ack = 16;
    for (size_t i = 0; i < 8; ++i) rules[i].proto = 255;
    assert(!packet(false, 2, 6, 80, 45000, syn));
    rules[0] = (nbl_acl_rule_t){.src=2, .mask=UINT32_MAX, .proto=6, .p0=80, .p1=80};
    assert(packet(false, 2, 6, 80, 45000, syn));
    assert(packet(true, 2, 6, 80, 45000, syn|ack));
    assert(!packet(true, 2, 6, 80, 45000, syn));
    assert(!packet(false, 3, 6, 80, 45000, syn));
    rules[1] = rules[0]; rules[1].src = 3;
    assert(packet(false, 3, 6, 80, 45000, syn));
    assert(!packet(false, 4, 6, 80, 45000, syn));
    assert(!packet(false, 3, 6, 81, 45000, syn));
    assert(!packet(true, 3, 6, 45000, 80, syn));
    rules[1].action = NBL_ACL_DROP;
    nbl_flow_prune(&state, rules, 8);
    assert(packet(false, 2, 6, 80, 45000, ack));
    assert(!packet(false, 3, 6, 80, 45000, ack));
    assert(!packet(true, 3, 6, 80, 45000, ack));
    rules[1].action = NBL_ACL_ACCEPT;
    assert(!packet(false, 3, 6, 80, 45000, ack));
    assert(packet(false, 3, 6, 80, 45000, syn));
    rules[2] = (nbl_acl_rule_t){.outbound=true,.src=5,.mask=UINT32_MAX,.proto=6,.p0=6000,.p1=6010};
    for (int port = 5999; port <= 6011; ++port) {
        assert(packet(true, 5, 6, 43000, port, syn) == (port >= 6000 && port <= 6010));
    }
    assert(packet(false, 5, 6, 43000, 6000, syn|ack));
    assert(!packet(false, 5, 6, 43000, 6000, syn));
    assert(!packet(false, 5, 6, 43001, 6000, ack));
    assert(!packet(true, 4, 6, 43000, 6000, syn));
    rules[3] = rules[2]; rules[3].action = NBL_ACL_DROP;
    assert(!packet(false, 5, 6, 43000, 6000, ack));
    assert(!packet(true, 5, 6, 43000, 6000, syn));
    memset(&state, 0, sizeof(state));
    assert(!packet(false, 5, 6, 43000, 6001, ack));
    rules[4] = (nbl_acl_rule_t){.outbound=true,.src=6,.mask=UINT32_MAX,.proto=17,.p0=53,.p1=53};
    assert(packet(true, 6, 17, 43001, 53, 0));
    listener = false;
    assert(packet(false, 6, 17, 43001, 53, 0));
    assert(!packet(false, 6, 17, 43001, 54, 0));
    now += 121;
    assert(!packet(false, 6, 17, 43001, 53, 0));
    rules[5] = (nbl_acl_rule_t){.src=6,.mask=UINT32_MAX,.proto=17,.p0=7000,.p1=7001};
    assert(!packet(false, 6, 17, 7000, 123, 0));
    listener = true;
    assert(packet(false, 6, 17, 7000, 123, 0));
    assert(packet(true, 6, 17, 7000, 123, 0));
    rules[6] = (nbl_acl_rule_t){.src=7,.mask=UINT32_MAX,.proto=1};
    assert(!packet(true, 7, 1, 42, 0, 8));
    assert(packet(false, 7, 1, 42, 0, 8));
    assert(!packet(true, 7, 1, 43, 0, 0));
    assert(packet(true, 7, 1, 42, 0, 0));
    assert(!packet(true, 7, 1, 42, 0, 0));
    assert(!packet(true, 7, 1, 42, 0, 3));
    memset(&state, 0, sizeof(state));
    for (int i = 0; i < CONFIG_NBL_CT_ENTRIES; ++i)
        assert(packet(false, 2, 6, 80, 40000+i, syn));
    assert(!packet(false, 2, 6, 80, 49000, syn));
    assert(packet(true, 2, 6, 80, 40000, syn|ack));
    now += 31;
    assert(packet(false, 2, 6, 80, 49000, syn));
    puts("Directional TCP, UDP, ICMP, expiry, revocation, capacity and default deny passed");
}
