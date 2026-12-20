#include "policy.h"
#include <string.h>

static bool alnum_ascii(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

bool nb_origin(const char *url)
{
    if (strncmp(url, "https://", 8) || strlen(url) >= 128) return false;
    const char *host = url + 8;
    const char *p = host;
    size_t label = 0;
    for (; *p && *p != ':'; ++p) {
        if (*p == '.') {
            if (!label || p[-1] == '-') return false;
            label = 0;
        } else {
            if (!alnum_ascii(*p) && (*p != '-' || !label)) return false;
            if (++label > 63) return false;
        }
    }
    if (!label || p[-1] == '-' || p - host >= 96) return false;
    if (strspn(host, "0123456789.") == (size_t)(p - host)) return false;
    if (!*p) return true;
    unsigned port = 0;
    while (*++p) {
        if (*p < '0' || *p > '9') return false;
        port = 10 * port + (*p - '0');
        if (port > 65535) return false;
    }
    return port > 0;
}

bool nb_key(const char *key)
{
    size_t len = strlen(key);
    if (len < 16 || len > 63) return false;
    for (; *key; ++key) if (!alnum_ascii(*key) && *key != '-') return false;
    return true;
}

bool nb_allowed(const uint8_t *h, size_t len, const uint8_t peer[4], uint16_t port)
{
    return len >= 40 && h[0] == 0x45 && !(h[6] & 0x3f) && !h[7] &&
           h[9] == 6 && !memcmp(h + 12, peer, 4) &&
           ((h[22] << 8) | h[23]) == port;
}
