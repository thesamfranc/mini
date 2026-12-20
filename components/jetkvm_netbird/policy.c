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

bool nb_overlay(uint32_t address)
{
    return (address & 0xffc00000u) == 0x64400000u;
}
