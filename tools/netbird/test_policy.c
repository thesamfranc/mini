#include "policy.h"
#include <assert.h>
#include <string.h>

int main(void)
{
    assert(nb_origin("https://control.example:443"));
    assert(nb_origin("https://control.example"));
    const char *invalid[] = {"https://192.0.2.1:443", "https://127.1", "http://control", "https://", "https://foo/bar", "https://user@host",
        "https://foo:0", "https://a:-1", "https://foo:", "https://foo:65536",
        "https://foo..test", "https://a?b", "https://a-.", "https://a\n"};
    for (size_t i = 0; i < sizeof(invalid)/sizeof(*invalid); ++i) assert(!nb_origin(invalid[i]));
    char dummy[65];
    memset(dummy, 'x', sizeof(dummy));
    dummy[64] = 0;
    assert(!nb_key(dummy));
    dummy[63] = 0;
    assert(nb_key(dummy));
    dummy[8] = '\r';
    assert(!nb_key(dummy));
    assert(!nb_key(""));

    const uint8_t peer[4] = {192, 0, 2, 1};
    uint8_t h[40] = {[0] = 0x45, [9] = 6, [23] = 80};
    memcpy(h + 12, peer, sizeof(peer));
    assert(nb_allowed(h, sizeof(h), peer, 80));
    assert(!nb_allowed(h, 39, peer, 80));
    assert(!nb_allowed(h, 40, peer, 443));
    const unsigned offsets[] = {0, 6, 7, 9, 12, 15, 22, 23};
    for (size_t i = 0; i < sizeof(offsets)/sizeof(*offsets); ++i) {
        h[offsets[i]] ^= 0x20;
        assert(!nb_allowed(h, sizeof(h), peer, 80));
        h[offsets[i]] ^= 0x20;
    }
}
