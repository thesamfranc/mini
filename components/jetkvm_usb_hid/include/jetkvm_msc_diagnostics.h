/* SPDX-License-Identifier: MIT */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint64_t read_bytes;
    uint32_t age_ms; /* UINT32_MAX before first observation. */
    uint32_t read_age_ms;
    uint32_t lba;    /* Last READ(10) fragment, retained across polls. */
    uint32_t offset;
    uint32_t length;
    uint32_t max_read_us;
    uint32_t read_calls;
    uint32_t read_errors;
    int32_t read_error; /* Last failed read, with FatFs result when available. */
    uint16_t block_size;
    uint8_t opcode;
    uint8_t sense_key;
    uint8_t asc;
    uint8_t ascq;
    uint8_t fat_result;
    bool host_medium; /* Host has been told of this generation on this LUN. */
} jetkvm_msc_lun_diagnostics_t;

typedef struct {
    uint32_t generation;
    uint32_t bus_resets;
    jetkvm_msc_lun_diagnostics_t lun[2];
} jetkvm_msc_diagnostics_t;

void jetkvm_usb_hid_get_msc_diagnostics(jetkvm_msc_diagnostics_t *out);

#ifdef __cplusplus
}
#endif
