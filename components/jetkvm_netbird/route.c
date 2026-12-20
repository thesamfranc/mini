#include "lwip/etharp.h"
#include "lwip/ip4.h"
#include "lwip/netif.h"
#include "policy.h"

static struct netif *tunnel(void)
{
    struct netif *n;
    NETIF_FOREACH(n) {
        if (n->name[0] == 'w' && n->name[1] == 'g') return n;
    }
    return NULL;
}

static bool protected_ip(struct netif *wg, const ip4_addr_t *ip)
{
    return ip && (nb_overlay(lwip_ntohl(ip4_addr_get_u32(ip))) ||
                  (wg && !ip4_addr_isany_val(*netif_ip4_netmask(wg)) &&
                   ip4_addr_netcmp(ip, netif_ip4_addr(wg), netif_ip4_netmask(wg))));
}

struct netif *__real_ip4_route_src_hook(const ip4_addr_t *, const ip4_addr_t *);

struct netif *__wrap_ip4_route_src_hook(const ip4_addr_t *src, const ip4_addr_t *dst)
{
    struct netif *wg = tunnel();
    if (wg && (protected_ip(wg, dst) || (src && ip4_addr_eq(src, netif_ip4_addr(wg)))))
        return wg;
    return __real_ip4_route_src_hook(src, dst);
}

/* NULL from the route hook permits lwIP's default route. Stop that path too,
 * including explicit interface selection and the interval before first sync. */
err_t __real_etharp_output(struct netif *, struct pbuf *, const ip4_addr_t *);

err_t __wrap_etharp_output(struct netif *netif, struct pbuf *p, const ip4_addr_t *dst)
{
    struct netif *wg = tunnel();
    if (protected_ip(wg, dst)) return ERR_RTE;
    if (wg && p->tot_len >= 20) {
        ip4_addr_t source;
        if (pbuf_copy_partial(p, &source.addr, 4, 12) != 4 ||
            ip4_addr_eq(&source, netif_ip4_addr(wg))) return ERR_RTE;
    }
    return __real_etharp_output(netif, p, dst);
}
