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

    assert(nb_overlay(0x64400000u) && nb_overlay(0x647fffffu));
    assert(!nb_overlay(0x643fffffu) && !nb_overlay(0x64800000u));
    assert(!nb_overlay(0xc0a80001u));
}
