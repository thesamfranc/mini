#include "policy.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef int nvs_handle_t;
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_ERR_INVALID_STATE 1
#define NVS_READONLY 0
static int nvs_open(const char *s, int m, int *h) {
    assert(!strcmp(s, "nbl") && !m);
    *h = 1;
    return 0;
}
static void nvs_close(int h) { assert(h == 1); }
static struct {
    char origin[128];
    uint8_t peer[4];
} old = {"https://example.org", {100, 80, 0, 1}};
static int nvs_get_blob(int h, const char *k, void *d, size_t *n) {
    assert(h == 1 && !strcmp(k, "mini") && *n == sizeof(old));
    memcpy(d, &old, *n);
    return 0;
}
#include "load.inc"
int main(void) {
    assert(load() == 0 && !strcmp(config.origin, old.origin));
    memset(&config, 0, sizeof(config));
    memset(old.peer, 0, 4);
    assert(load() == 0 && !strcmp(config.origin, old.origin));
    old.origin[127] = 1;
    assert(load() == ESP_ERR_INVALID_STATE);
    puts("PASS: original NVS layout, ignored legacy address, restart, malformed origin");
}
