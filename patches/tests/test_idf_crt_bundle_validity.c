#include <assert.h>
#include <stdint.h>
#include <stddef.h>

#define CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_CROSS_SIGNED_VERIFY 1
#define MBEDTLS_X509_BADCERT_EXPIRED 1
#define MBEDTLS_X509_BADCERT_FUTURE 2
#define MBEDTLS_X509_BADCERT_NOT_TRUSTED 4
#define MBEDTLS_X509_BADCERT_BAD_MD 8
#define MBEDTLS_X509_BADCERT_CN_MISMATCH 16
#define MBEDTLS_ERR_X509_FATAL_ERROR -1
#define MBEDTLS_ERR_X509_CERT_VERIFY_FAILED -2
#define ESP_LOGE(...)
#define ESP_LOGD(...)
#define ESP_LOGI(...)
#define likely(x) (x)
#define unlikely(x) (x)

typedef struct {
    struct { unsigned char *p; size_t len; } raw, subject_raw, issuer_raw;
    struct { int year; } valid_from, valid_to;
} mbedtls_x509_crt;
typedef unsigned char *cert_t;
static unsigned char anchor;
static cert_t s_crt_bundle = &anchor;
static cert_t esp_crt_find_cert(unsigned char *p, size_t n)
{
    return p == &anchor && n == 1 ? p : NULL;
}
#define esp_crt_check_signature(...) 0
#include "callback.inc"

static void check(mbedtls_x509_crt crt, uint32_t flags, uint32_t expected)
{
    assert(esp_crt_verify_callback(NULL, &crt, 1, &flags) == 0);
    assert(flags == expected);
}

int main(void)
{
    mbedtls_x509_crt root = {.subject_raw = {&anchor, 1}};
    mbedtls_x509_crt real = root;
    real.raw.p = &anchor;
    real.issuer_raw = root.subject_raw;
    const uint32_t mismatch = MBEDTLS_X509_BADCERT_CN_MISMATCH;
    const uint32_t unknown = MBEDTLS_X509_BADCERT_NOT_TRUSTED;
    const uint32_t times[] = {MBEDTLS_X509_BADCERT_EXPIRED, MBEDTLS_X509_BADCERT_FUTURE};
    for (size_t i = 0; i < 2; i++) {
        uint32_t t = times[i];
        check(root, t, 0);
        check(root, t | mismatch, mismatch);
        check(real, t, t);
        check(real, t | unknown, t | unknown);
        mbedtls_x509_crt other = root;
        other.subject_raw.len = 0;
        check(other, t, t);
        other = root;
        other.valid_to.year = 2030;
        check(other, t, t);
        s_crt_bundle = NULL;
        check(root, t, t);
        s_crt_bundle = &anchor;
    }
    check(real, mismatch, mismatch);
}
