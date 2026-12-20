// SPDX-License-Identifier: MIT
#pragma once

#include <string.h>
#include <stdint.h>
#include <stdio.h>

#ifndef JETKVM_OTA_OWNER_URL
#define JETKVM_OTA_OWNER_URL ""
#endif

#include "jetkvm_ota_semver.h"

#ifndef JETKVM_OTA_OWNER_FINGERPRINT
#define JETKVM_OTA_OWNER_FINGERPRINT ""
#endif

static inline bool owner_feed_allowed(const char *url, const char *stock_url,
                                      const char *fingerprint)
{
    return strcmp(url, stock_url) == 0 ||
           (strlen(fingerprint) == 40U && strncmp(url, "https://", 8) == 0 &&
            strchr(url, '%') == NULL);
}

static inline bool owner_version_allowed(const char *current, const char *remote,
                                         const char *requested, bool stock)
{
    jetkvm_ota_semver_t from, to;
    if (!jetkvm_ota_semver_parse(remote, &to) ||
        (*requested && strcmp(requested, remote) != 0)) {
        return false;
    }
    if (stock) {
        return *requested && !to.prerelease_len;
    }
    return jetkvm_ota_semver_parse(current, &from) &&
           jetkvm_ota_semver_compare(&to, &from) > 0;
}

static inline bool owner_api_recent(uint32_t now_s, uint32_t last_s)
{
    return last_s != 0 && now_s - last_s < 300U;
}

static inline bool owner_auto_offer(const char *origin, const char *version,
                                    const char *image, const char *signature,
                                    const char *previous)
{
    jetkvm_ota_semver_t parsed;
    if (!origin[0] || !jetkvm_ota_semver_parse(version, &parsed) ||
        parsed.prerelease_len || strspn(version, "0123456789.") != strlen(version) ||
        (*previous && !owner_version_allowed(previous, version, "", false))) {
        return false;
    }
    char expected[256];
    int n = snprintf(expected, sizeof(expected), "%s/jetkvm-mini-%s.bin.sig", origin, version);
    if (n < 4 || (size_t)n >= sizeof(expected) || strcmp(expected, signature) != 0)
        return false;
    expected[n - 4] = 0;
    return strcmp(expected, image) == 0;
}
