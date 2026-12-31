/* SPDX-License-Identifier: MIT */

#include "boot_diagnostics.h"
#include "jetkvm_memory_policy.h"
#include "jetkvm_msc_diagnostics.h"

static bool add_lun(cJSON *list, const jetkvm_msc_lun_diagnostics_t *lun)
{
    cJSON *item = cJSON_CreateObject();
    if (!item || !cJSON_AddItemToArray(list, item)) {
        cJSON_Delete(item);
        return false;
    }
    return (lun->age_ms == UINT32_MAX ?
            cJSON_AddNullToObject(item, "ageMs") :
            cJSON_AddNumberToObject(item, "ageMs", lun->age_ms)) &&
        (lun->read_age_ms == UINT32_MAX ?
            cJSON_AddNullToObject(item, "readAgeMs") :
            cJSON_AddNumberToObject(item, "readAgeMs", lun->read_age_ms)) &&
        cJSON_AddBoolToObject(item, "hostMedium", lun->host_medium) &&
        cJSON_AddNumberToObject(item, "opcode", lun->opcode) &&
        cJSON_AddNumberToObject(item, "blockSize", lun->block_size) &&
        cJSON_AddNumberToObject(item, "lba", lun->lba) &&
        cJSON_AddNumberToObject(item, "offset", lun->offset) &&
        cJSON_AddNumberToObject(item, "length", lun->length) &&
        cJSON_AddNumberToObject(item, "readCalls", lun->read_calls) &&
        cJSON_AddNumberToObject(item, "readBytes", (double)lun->read_bytes) &&
        cJSON_AddNumberToObject(item, "readErrors", lun->read_errors) &&
        cJSON_AddNumberToObject(item, "maxReadUs", lun->max_read_us) &&
        cJSON_AddNumberToObject(item, "readError", lun->read_error) &&
        cJSON_AddNumberToObject(item, "fatResult", lun->fat_result) &&
        cJSON_AddNumberToObject(item, "senseKey", lun->sense_key) &&
        cJSON_AddNumberToObject(item, "asc", lun->asc) &&
        cJSON_AddNumberToObject(item, "ascq", lun->ascq);
}

bool webrtc_boot_diagnostics(cJSON *result)
{
    jetkvm_msc_diagnostics_t usb;
    jetkvm_usb_hid_get_msc_diagnostics(&usb);
    if (!cJSON_AddNumberToObject(result, "generation", usb.generation) ||
        !cJSON_AddNumberToObject(result, "busResets", usb.bus_resets)) {
        return false;
    }
    cJSON *luns = cJSON_AddArrayToObject(result, "luns");
    if (!luns || !add_lun(luns, &usb.lun[0]) || !add_lun(luns, &usb.lun[1])) {
        return false;
    }
    jetkvm_memory_policy_ota_admission_t m;
    if (!jetkvm_memory_policy_get_ota_admission(&m)) {
        return cJSON_AddNullToObject(result, "ota") != NULL;
    }
    cJSON *ota = cJSON_AddObjectToObject(result, "ota");
    return ota &&
        cJSON_AddStringToObject(ota, "reason", m.reason) &&
        cJSON_AddNumberToObject(ota, "admitted", m.admitted) &&
        cJSON_AddNumberToObject(ota, "denied", m.denied) &&
        cJSON_AddNumberToObject(ota, "released", m.released) &&
        cJSON_AddNumberToObject(ota, "active", m.active) &&
        cJSON_AddNumberToObject(ota, "internalFree", m.internal_free) &&
        cJSON_AddNumberToObject(ota, "internalLargest", m.internal_largest) &&
        cJSON_AddNumberToObject(ota, "dmaFree", m.dma_free) &&
        cJSON_AddNumberToObject(ota, "dmaLargest", m.dma_largest) &&
        cJSON_AddNumberToObject(ota, "psramFree", m.psram_free) &&
        cJSON_AddNumberToObject(ota, "psramLargest", m.psram_largest) &&
        cJSON_AddNumberToObject(ota, "reservedInternal", m.reserved_internal) &&
        cJSON_AddNumberToObject(ota, "reservedDma", m.reserved_dma) &&
        cJSON_AddNumberToObject(ota, "reservedPsram", m.reserved_psram) &&
        cJSON_AddNumberToObject(ota, "activeReservations", m.active_reservations) &&
        cJSON_AddNumberToObject(ota, "requestedBytes", m.requested_bytes);
}
