#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

bool nb_origin(const char *url);
bool nb_key(const char *key);
bool nb_allowed(const uint8_t *header, size_t length, const uint8_t peer[4], uint16_t port);
