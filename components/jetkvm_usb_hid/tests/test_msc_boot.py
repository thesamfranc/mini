"""Run production MSC callbacks, local reads and both read-ahead paths."""
import os
from pathlib import Path
import subprocess
import tempfile

usb = Path(__file__).resolve().parents[1]
vm = usb.parent / "jetkvm_virtual_media"
media = (vm / "jetkvm_virtual_media.c").read_text()
hid = (usb / "jetkvm_usb_hid.c").read_text()


def section(source, start, end):
    i = source.index(start)
    return source[i:source.index(end, i)]


def function(source, signature):
    return section(source, signature, "\n}") + "\n}\n"


storage = (
    section(media, "#define STORAGE_MOUNT_POINT", "static const char *TAG")
    + "static virtual_media_context_t s_ctx;\n"
    + section(media, "static esp_err_t lock_context(void)", "static void unlock_context(void)")
    + function(media, "static void unlock_context(void)")
    + function(media, "static esp_err_t fat_result(FRESULT result)\n{")
    + function(media, "static uint64_t logical_capacity_locked")
    + function(media, "static esp_err_t storage_read_locked")
    + section(media, "static _Atomic uint32_t s_medium_generation", "#if JETKVM_TF_UPLOAD_COPY_PIPELINE")
    + function(media, "static void prefetch_schedule_locked")
    + "static void run_prefetch(void) { do { assert(lock_context() == ESP_OK);\n"
    + "int64_t worker_run_us = esp_timer_get_time();\n"
    + section(media, "int64_t lock_acquired_us = esp_timer_get_time();\n            bool slot_job",
              "\n        }\n    }\n}")
    + "} while (0); }\n"
    + function(media, "uint32_t jetkvm_virtual_media_medium_generation")
    + function(media, "esp_err_t jetkvm_virtual_media_get_medium")
    + function(media, "esp_err_t jetkvm_virtual_media_capacity")
    + function(media, "static bool try_tf_slot_hit")
    + function(media, "esp_err_t jetkvm_virtual_media_read(")
    + function(media, "bool jetkvm_virtual_media_is_remote")
)
callbacks = (
    section(hid, "static uint32_t s_msc_block_count;", "static SemaphoreHandle_t s_report_mutex")
    + section(hid, "static uint32_t msc_block_count(", "typedef struct {")
    + section(hid, "#define MSC_LUN_COUNT", "bool tud_msc_is_writable_cb")
    + function(hid, "void tud_msc_capacity_cb")
    + function(hid, "static int32_t msc_read(")
    + section(hid, "typedef struct {\n    uint32_t sequence;\n    uint8_t lun;", "static void msc_read_done(")
    + function(hid, "int32_t tud_msc_read10_cb")
    + function(hid, "void tud_msc_read10_complete_cb")
    + function(hid, "void tud_msc_scsi_complete_cb")
    + function(hid, "static void msc_drive_start(void)")
)
with tempfile.TemporaryDirectory() as d:
    build = Path(d)
    (build / "storage.inc").write_text(storage)
    (build / "callbacks.inc").write_text(callbacks)
    subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-O2", "-Wall", "-Wextra",
                    "-Werror", "-Wno-unused-parameter", f"-I{build}", f"-I{usb}/include", f"-I{vm}/include",
                    f"-I{vm}/tests/download/compat", str(usb / "tests/msc_boot.c"),
                    "-o", str(build / "test")], check=True)
    subprocess.run([str(build / "test")], check=True)
