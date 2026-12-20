#pragma once

#include <stdbool.h>
#include <stdint.h>

void jetkvm_netbird_start(void);
bool jetkvm_netbird_address(uint8_t ipv4[4]);
uint8_t jetkvm_netbird_status(bool online);
