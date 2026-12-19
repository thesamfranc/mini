// SPDX-License-Identifier: MIT
#pragma once

#include <string.h>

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
