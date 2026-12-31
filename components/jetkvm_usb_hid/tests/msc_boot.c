/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <limits.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "jetkvm_usb_hid.h"
#include "jetkvm_virtual_media.h"

#define JETKVM_TF_MSC_PREFETCH 1
#define ESP_ERR_TIMEOUT 0x107
#define JETKVM_UPLOAD_SHA256_HEX_LENGTH 64U
#define ESP_RETURN_ON_FALSE(x, err, ...) do { if (!(x)) return err; } while (0)
#define ESP_RETURN_ON_ERROR(x, ...) do { int e = (x); if (e) return e; } while (0)
#define ESP_LOGW(...) ((void)0)
#define pace_http_read_locked(n) abort()
#define jetkvm_http_range_reader_read(...) (abort(), ESP_FAIL)
#define jetkvm_builtin_image_read(...) (abort(), false)
typedef void jetkvm_http_range_reader_t, sdmmc_card_t;
typedef void *TaskHandle_t, *sd_pwr_ctrl_handle_t;
typedef int *SemaphoreHandle_t, StaticSemaphore_t;
typedef unsigned char BYTE;
typedef unsigned int UINT;
typedef uint64_t FSIZE_t, FIL;
typedef enum { FR_OK, FR_DISK_ERR, FR_NO_FILE, FR_NO_PATH, FR_INVALID_NAME,
               FR_INVALID_PARAMETER, FR_NOT_ENOUGH_CORE, FR_EXIST, FR_DENIED,
               FR_LOCKED, FR_TIMEOUT = 15 } FRESULT;
static int64_t now;
static int64_t esp_timer_get_time(void) { return ++now; }
static int critical;
#define pdTRUE 1
#define portMAX_DELAY UINT32_MAX
#define uxTaskGetStackHighWaterMark(task) 0
#define xTaskNotifyGive(task) ((void)(task))
static int xSemaphoreTake(int *mutex, uint32_t wait) {
    assert(!critical && wait == portMAX_DELAY && !*mutex);
    *mutex = 1;
    return pdTRUE;
}
static void xSemaphoreGive(int *mutex) { assert(*mutex); *mutex = 0; }
#define f_tell(fp) (*(fp))
static FRESULT fault;
static uint64_t fat_bytes;
static FRESULT f_lseek(FIL *fp, FSIZE_t offset) {
    *fp = offset;
    return FR_OK;
}
static FRESULT f_read(FIL *fp, void *data, UINT size, UINT *read_size) {
    assert(!critical && !(size % 8));
    if (fault) {
        jetkvm_msc_diagnostics_t snapshot;
        jetkvm_usb_hid_get_msc_diagnostics(&snapshot);
        assert(snapshot.lun[1].opcode == 0x28 && snapshot.lun[1].lba == 0);
        now += 3000000;
        return fault;
    }
    for (UINT i = 0; i < size; i += 8) {
        memcpy((BYTE *)data + i, fp, 8);
        *fp += 8;
    }
    fat_bytes += size;
    *read_size = size;
    return FR_OK;
}
#define s_ctx media
#include "storage.inc"
#undef s_ctx

static struct { jetkvm_usb_hid_state_t state; } s_ctx;
static void check_mapping(void);
#define portENTER_CRITICAL(lock) do { assert(!critical); critical = 1; } while (0)
#define portEXIT_CRITICAL(lock) do { assert(critical); critical = 0; check_mapping(); } while (0)
#define portENTER_CRITICAL_ISR portENTER_CRITICAL
#define portEXIT_CRITICAL_ISR portEXIT_CRITICAL
enum { TINYUSB_PORT_HIGH_SPEED_0, DCD_EVENT_BUS_RESET, DCD_EVENT_UNPLUGGED,
       SCSI_SENSE_ILLEGAL_REQUEST = 5, SCSI_SENSE_NOT_READY = 2,
       SCSI_SENSE_UNIT_ATTENTION = 6, TUD_MSC_RET_ERROR = -1, TUD_MSC_RET_ASYNC = -2 };
typedef struct {
    uint8_t peripheral_device_type, is_removable, vendor_id[8], product_id[16], product_rev[4];
} scsi_inquiry_resp_t;
static uint8_t key, asc;
static void tud_msc_set_sense(uint8_t lun, uint8_t k, uint8_t code, uint8_t q) {
    assert(lun < 2 && !q);
    key = k;
    asc = code;
}
#include "callbacks.inc"

static void check_mapping(void) {
    uint32_t generation = jetkvm_virtual_media_medium_generation();
    for (uint8_t lun = 0; lun < MSC_LUN_COUNT; ++lun) {
        if (generation && s_msc_host_generation[lun] == generation) {
            assert(msc_lun_mode(lun) == media.mode);
        }
    }
}

static void mount_image(jetkvm_virtual_media_mode_t mode, uint64_t size) {
    prefetch_invalidate_locked();
    media.image_open = size != 0;
    media.mode = mode;
    media.image_size = size;
    atomic_fetch_add(&s_medium_generation, 1);
}
static void command(uint8_t lun, uint8_t op) {
    tud_msc_scsi_complete_cb(lun, (const uint8_t[16]){op});
}
static void probe(uint8_t lun, unsigned block) {
    scsi_inquiry_resp_t info;
    assert(tud_msc_inquiry2_cb(lun, &info, sizeof(info)) == sizeof(info));
    assert(info.peripheral_device_type == (block == 512 ? 0 : 5));
    command(lun, 0x12);
    uint8_t empty = 1 - lun;
    assert(!tud_msc_test_unit_ready_cb(empty) && key == 2 && asc == 0x3a);
    command(empty, 0);
    uint32_t count;
    uint16_t bs;
    tud_msc_capacity_cb(empty, &count, &bs);
    assert(!count);
    command(empty, 0x25);
    assert(!tud_msc_test_unit_ready_cb(lun) && key == 6 && asc == 0x28);
    command(lun, 0);
    assert(tud_msc_test_unit_ready_cb(lun));
    command(lun, 0);
    tud_msc_capacity_cb(lun, &count, &bs);
    assert(bs == block && (uint64_t)count * bs == media.image_size);
    command(lun, 0x25);
    jetkvm_msc_diagnostics_t d;
    jetkvm_usb_hid_get_msc_diagnostics(&d);
    assert(d.lun[lun].host_medium && !d.lun[empty].host_medium);
    assert(d.lun[lun].opcode == 0x25 && d.lun[lun].block_size == block);
    assert(d.lun[lun].sense_key == 6 && d.lun[lun].asc == 0x28);
    assert(d.lun[empty].sense_key == 2 && d.lun[empty].asc == 0x3a);
}
static void check(uint8_t lun, uint64_t byte, uint32_t size) {
    uint64_t data[2048];
    unsigned block = media.mode == JETKVM_VIRTUAL_MEDIA_MODE_DISK ? 512 : 2048;
    assert(size <= sizeof(data) && !(byte % 8));
    int32_t result = tud_msc_read10_cb(lun, byte / block, byte % block, data, size);
    assert(result == (int32_t)size);
    for (size_t i = 0; i < size / 8; ++i) assert(data[i] == byte + 8 * i);
    tud_msc_read10_complete_cb(lun);
    if (media.tf_slot_job_pending || media.prefetch_job_pending) run_prefetch();
}
static void check_scattered_reads(uint8_t lun, unsigned block) {
    const uint64_t start = fat_bytes;
    const unsigned probes = 128;
    for (unsigned i = 0; i < probes; ++i) {
        uint64_t sector = (i * 43U) % probes;
        check(lun, sector << 26, block);
    }
    const uint64_t requested = probes * block;
    fprintf(stderr, "MSC scattered %u-byte probes: %llu requested, %llu FatFs bytes\n",
            block, (unsigned long long)requested, (unsigned long long)(fat_bytes - start));
    assert(fat_bytes - start == requested);
}
static void check_small_stream(uint8_t lun, unsigned block) {
    const uint64_t base = 5ULL << 30;
    const uint64_t jobs = media.io_stats.prefetch_jobs;
    const uint64_t hits = media.tf_fast_calls;
    check(lun, base, block);
    assert(media.io_stats.prefetch_jobs == jobs);
    check(lun, base + block, block);
    assert(media.io_stats.prefetch_jobs == jobs + 1);
    check(lun, base + 2 * block, block);
    assert(media.tf_fast_calls == hits + 1);
}
int main(void) {
    static uint8_t cache[TF_READAHEAD_BYTES];
    media.tf_cache = cache;
    media.prefetch_task = cache;
    media.mutex = &media.mutex_storage;
    media.prefetch_slot_mutex = &media.prefetch_slot_mutex_storage;
    const uint64_t disk = 13690208256ULL, cd = 9015142400ULL;
    uint8_t data[2048];
    msc_drive_start();
    assert(tud_msc_get_maxlun_cb() == 2);
    mount_image(JETKVM_VIRTUAL_MEDIA_MODE_DISK, disk);
    assert(tud_msc_read10_cb(1, 0, 0, data, 512) < 0);
    tud_msc_read10_complete_cb(1);
    probe(1, 512);
    check_scattered_reads(1, 512);
    check_scattered_reads(1, 4096);
    check_small_stream(1, 512);
    uint64_t positions[] = {0, 2048 * 512, 12282080256ULL, 12285185024ULL,
                            12256906240ULL, disk - 512, 12302478336ULL};
    for (size_t i = 0; i < sizeof(positions) / sizeof(*positions); ++i) check(1, positions[i], 512);
    for (uint64_t edge = 4ULL << 30; edge <= (8ULL << 30); edge *= 2) {
        check(1, edge - 512, 1024);
        check(1, edge + 512, 512);
    }
    for (uint64_t i = 0; i < 631913987; i += 16384) check(1, 12302478336ULL + i, 16384);
    assert(media.tf_fast_calls > 30000 && media.io_stats.prefetch_jobs > 4000);
    jetkvm_msc_diagnostics_t d;
    jetkvm_usb_hid_get_msc_diagnostics(&d);
    assert(d.generation == 1 && !d.bus_resets && d.lun[0].read_age_ms == UINT32_MAX);
    assert(d.lun[1].opcode == 0x28 && d.lun[1].length == 16384);
    assert(d.lun[1].read_bytes == s_ctx.state.msc_read_bytes);
    assert(d.lun[1].read_calls == s_ctx.state.msc_read_calls && d.lun[1].read_errors == 1);
    now += 10000000;
    command(1, 0);
    jetkvm_usb_hid_get_msc_diagnostics(&d);
    assert(d.lun[1].read_age_ms >= 10000 && d.lun[1].age_ms == 0 && !d.lun[1].opcode);
    fault = FR_TIMEOUT;
    assert(tud_msc_read10_cb(1, 0, 0, data, 512) < 0);
    tud_event_hook_cb(0, DCD_EVENT_BUS_RESET, true);
    jetkvm_usb_hid_get_msc_diagnostics(&d);
    assert(d.bus_resets == 1 && d.lun[1].read_errors == 2);
    assert(d.lun[1].read_error == ESP_ERR_TIMEOUT && d.lun[1].fat_result == FR_TIMEOUT);
    assert(d.lun[1].max_read_us >= 3000000);
    fault = FR_OK;
    check(1, 0, 512);
    msc_drive_start();
    probe(0, 512);
    check(0, disk - 512, 512);
    jetkvm_usb_hid_get_msc_diagnostics(&d);
    assert(d.lun[0].lba == disk / 512 - 1 && d.lun[0].length == 512);
    assert(d.lun[1].read_calls == 0 && d.bus_resets == 1);
    mount_image(JETKVM_VIRTUAL_MEDIA_MODE_CDROM, cd);
    jetkvm_usb_hid_get_msc_diagnostics(&d);
    assert(d.generation == 2 && d.bus_resets == 0);
    assert(!d.lun[0].host_medium && !d.lun[1].host_medium);
    assert(d.lun[0].age_ms == UINT32_MAX && !d.lun[0].read_calls);
    assert(tud_msc_read10_cb(0, 0, 0, data, 512) < 0);
    tud_msc_read10_complete_cb(0);
    probe(1, 2048);
    check_scattered_reads(1, 2048);
    check_small_stream(1, 2048);
    check(1, 0, 2048);
    check(1, (8ULL << 30) - 2048, 4096);
    check(1, cd - 2048, 2048);
    mount_image(JETKVM_VIRTUAL_MEDIA_MODE_DISK, disk);
    probe(0, 512);
    check(0, 12282080256ULL, 512);
    prefetch_invalidate_locked();
    media.tf_cache = NULL;
    check_scattered_reads(0, 512);
    check(0, (8ULL << 30) - 1024, 512);
    check(0, (8ULL << 30) - 512, 512);
    assert(media.prefetch_ready);
    const uint64_t hits = media.io_stats.prefetch_hits;
    check(0, 8ULL << 30, 16384);
    assert(media.io_stats.prefetch_hits == hits + 1);
    check(0, 12282080256ULL + 8, 504);
    jetkvm_usb_hid_get_msc_diagnostics(&d);
    assert(d.lun[0].offset == 8 && d.lun[0].length == 504);
    printf("MSC boot replay OK: %llu bytes, %llu slot hits, %llu prefetch jobs\n",
           (unsigned long long)s_ctx.state.msc_read_bytes,
           (unsigned long long)media.tf_fast_calls, (unsigned long long)media.io_stats.prefetch_jobs);
}
