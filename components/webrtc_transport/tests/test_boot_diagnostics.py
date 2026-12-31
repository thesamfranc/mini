"""Render both LUNs and the OTA sample through the firmware's cJSON path."""
import json
from pathlib import Path
import subprocess
import tempfile

component = Path(__file__).resolve().parents[1]
cjson = component.parents[1] / "managed_components/espressif__cjson/cJSON"
assert ".get_boot_diagnostics = webrtc_boot_diagnostics," in (
    component / "webrtc_data_channels.c").read_text()
harness = r"""
#include "boot_diagnostics.h"
#include "jetkvm_memory_policy.h"
#include "jetkvm_msc_diagnostics.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static bool ready;
void jetkvm_usb_hid_get_msc_diagnostics(jetkvm_msc_diagnostics_t *out)
{
    *out = (jetkvm_msc_diagnostics_t) {
        .generation = 3, .bus_resets = 2,
        .lun = {{.age_ms = UINT32_MAX, .read_age_ms = UINT32_MAX, .block_size = 2048},
                {.age_ms = 9, .read_age_ms = 42, .host_medium = true, .opcode = 0,
                 .block_size = 512, .lba = 24028278, .offset = 64, .length = 512,
                 .read_calls = 40000000, .read_bytes = 13690208256ULL,
                 .read_errors = 1, .read_error = -1, .fat_result = 15,
                 .max_read_us = 1001, .sense_key = 6, .asc = 40, .ascq = 0}}
    };
}
bool jetkvm_memory_policy_get_ota_admission(jetkvm_memory_policy_ota_admission_t *out)
{
    if (!ready) return false;
    *out = (jetkvm_memory_policy_ota_admission_t) {
        .reason = "dma-floor", .admitted = 2, .released = 2, .denied = 1,
        .internal_free = 103000, .dma_free = 78539, .psram_free = 5000000,
        .dma_largest = 16384, .requested_bytes = 13004
    };
    return true;
}
int main(void)
{
    for (int i = 0; i < 2; ++i) {
        ready = i == 1;
        cJSON *root = cJSON_CreateObject();
        assert(root && webrtc_boot_diagnostics(root));
        char *data = cJSON_PrintUnformatted(root);
        assert(data);
        puts(data);
        cJSON_free(data);
        cJSON_Delete(root);
    }
}
"""
with tempfile.TemporaryDirectory() as temp:
    folder = Path(temp)
    (folder / "main.c").write_text(harness)
    (folder / "esp_err.h").write_text("typedef int esp_err_t;\n")
    (folder / "sdkconfig.h").write_text("#define CONFIG_LWIP_TCP_WND_DEFAULT 262144\n")
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                    "-I", temp, "-I", component, "-I", cjson,
                    "-I", component.parent / "jetkvm_usb_hid/include",
                    "-I", component.parent / "jetkvm_memory_policy/include",
                    folder / "main.c", component / "boot_diagnostics.c", cjson / "cJSON.c",
                    "-lm", "-o", folder / "test"], check=True)
    lines = subprocess.check_output([folder / "test"]).splitlines()
    assert max(map(len, lines)) < 2048
    first, second = map(json.loads, lines)
    assert first["ota"] is None and first["luns"] == second["luns"]
    assert second["generation"] == 3 and second["busResets"] == 2
    cd, disk = second["luns"]
    assert cd["ageMs"] is None and cd["readAgeMs"] is None and not cd["hostMedium"]
    assert cd["blockSize"] == 2048
    assert disk == dict(ageMs=9, readAgeMs=42, hostMedium=True, opcode=0, blockSize=512,
                        lba=24028278, offset=64, length=512, readCalls=40000000,
                        readBytes=13690208256, readErrors=1, maxReadUs=1001, readError=-1,
                        fatResult=15, senseKey=6, asc=40, ascq=0)
    ota = second["ota"]
    assert ota["reason"] == "dma-floor" and ota["dmaFree"] == 78539
    assert ota["active"] == 0 and ota["released"] == ota["admitted"] == 2
    assert ota["denied"] == 1 and ota["requestedBytes"] == 13004
    print("Boot diagnostics JSON, unavailable and populated: PASS")
