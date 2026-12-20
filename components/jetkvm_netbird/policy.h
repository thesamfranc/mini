#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

bool nb_origin(const char *url);
bool nb_key(const char *key);
bool nb_overlay(uint32_t host_order_address);
