/* Included by test_tls_admission.py with the real memory policy and OTA guard. */
#include "jetkvm_ota.h"

#define JETKVM_NETBIRD 1
#define JETKVM_DEVICE_SKU "test"
#define jetkvm_time_sync_ready() true
#define jetkvm_ota_validate_api_url(url) true
#define release_device_id(...) true
#define jetkvm_ota_local_versions(...) ((void)0)
#define compute_availability(...) ((void)0)
static struct {
    void *lock;
    jetkvm_ota_config_t config;
    jetkvm_ota_update_status_t status;
    jetkvm_ota_state_t state;
    struct { bool pending; } request;
    bool status_valid;
} s_ota = {.lock = &mutex_storage, .config.update_api_url = "https://test.invalid"};

#define jetkvm_ota_build_releases_url(out, capacity, api, ...) \
    ((void)device_id, (void)app_constraint, (void)system_constraint, (void)include_prerelease, \
     snprintf(out, capacity, "%s", api) > 0)

typedef void *esp_http_client_handle_t;
static enum { GOOD, OPEN_FAILED, READ_FAILED, NO_BUFFER } fault;
static unsigned opens;
static char body[4096];
#define jetkvm_memory_policy_control_alloc(n) (fault == NO_BUFFER ? NULL : body)
#define jetkvm_memory_policy_control_free(p) assert((p) == body)
#define esp_http_client_get_status_code(c) 200
#define esp_http_client_get_content_length(c) 0
#define esp_http_client_read(c, buf, n) (fault == READ_FAILED ? -1 : 0)
#define jetkvm_ota_parse_metadata(buf, n, meta) (memset(meta, 0, sizeof(*meta)), true)
#define esp_http_client_close(c) ((void)0)
#define esp_http_client_cleanup(c) assert(active_slots() > 0)

static esp_err_t http_open(esp_http_client_handle_t *client, const char *url, int timeout_ms)
{
    assert(active_slots() > 0 && !held && timeout_ms > 0 && !strncmp(url, "https://", 8));
    ++opens;
    *client = body;
    return fault == OPEN_FAILED ? ESP_FAIL : ESP_OK;
}

#include "ota_guard.h"

static void check_status(const char *error)
{
    jetkvm_ota_update_status_t status;
    assert(jetkvm_ota_check_update(NULL, NULL, false, &status) == ESP_OK);
    assert(!strcmp(status.error, error));
    assert(!held);
}

typedef jetkvm_memory_policy_ota_admission_t sample_t;

static sample_t sample(const char *reason)
{
    sample_t current;
    unsigned reads = heap_reads;
    assert(jetkvm_memory_policy_get_ota_admission(&current));
    assert(!held && heap_reads == reads);
    assert(strcmp(current.reason, reason) == 0);
    assert(current.admitted - current.released == current.active);
    return current;
}

static sample_t refusal(const char *reason)
{
    unsigned before = opens;
    check_status("not enough free memory for a secure connection to the update server");
    assert(opens == before);
    sample_t denied = sample(reason);
    assert(denied.requested_bytes == CONN && denied.active == 0);
    assert(denied.internal_free == memory.internal_free && denied.dma_free == memory.dma_free);
    assert(denied.psram_free == memory.psram_free && denied.psram_largest == memory.psram_largest);
    assert(denied.internal_largest == memory.internal_largest && denied.dma_largest == memory.dma_largest);
    return denied;
}

static void ota_admission(void)
{
    reset();
    sample_t current;
    assert(!jetkvm_memory_policy_get_ota_admission(&current));
    /* One SDIO frame frees its DMA buffer independently of policy tickets. */
    if (WIFI) {
        heap(INTERNAL_FLOOR + CONN, DMA_FLOOR + CONN);
        allocate(1604);
        drain_at = 3;
        check_status("");
        assert(delays == drain_at && opens == 1 && sample("admitted").denied == 0);
        assert(active_slots() == 0 && !timer_runs);
        reset();
        heap(INTERNAL_FLOOR + CONNECTION + QUEUE, DMA_FLOOR + CONNECTION + QUEUE);
        allocate(1604);
        drain_at = JETKVM_MEMORY_TLS_WAIT_MS / JETKVM_MEMORY_TLS_RETRY_MS;
        ota_http_guard_t image;
        assert(http_guard_init(&image, "https://test.invalid", true) == ESP_OK);
        assert(delays == drain_at && sample("admitted").denied == 0);
        http_guard_done(&image);
        assert(active_slots() == 0 && !timer_runs);
        opens = 0;
        reset();
        puts("OTA transient SDIO pressure: metadata and image recovered");
    }
    heap(154600, DMA_FLOOR + CONN - 1);
    assert(refusal("dma-floor").denied == 1);
    assert(opens == 0 && active_slots() == 0 && delays == JETKVM_MEMORY_TLS_WAIT_MS / JETKVM_MEMORY_TLS_RETRY_MS);
    printf("OTA TLS refusal at DMA=%u, HTTP opens=%u: PASS\n", memory.dma_free, opens);
    assert(xSemaphoreTake(s_reservation_mutex, 0) == pdTRUE);
    assert(!jetkvm_memory_policy_get_ota_admission(&current));
    xSemaphoreGive(s_reservation_mutex);
    ++memory.dma_free;
    check_status("");
    assert(opens == 1 && active_slots() == 0 && !timer_runs);
    fault = OPEN_FAILED;
    check_status("could not reach the update server");
    fault = READ_FAILED;
    check_status("could not reach the update server");
    fault = NO_BUFFER;
    check_status(OTA_ERROR_NO_MEMORY_CHECK);
    assert(opens == 4 && active_slots() == 0 && !timer_runs);
    current = sample("admitted");
    assert(current.released == 4 && current.active == 0 && current.denied == 1);
    fault = GOOD;

    heap(INTERNAL_FLOOR + CONN - 1, DMA_FLOOR + CONN);
    refusal("internal-floor");
    ++memory.internal_free;
    memory.internal_largest = CONNECTION - 1;
    refusal("internal-block");
    memory.internal_largest = CONNECTION;
    memory.dma_largest = CONNECTION - 1;
    refusal("dma-block");
    memory.dma_largest = CONNECTION;
    check_status("");

    reset();
    reservation_t other = {0};
    heap(INTERNAL_FLOOR + 2 * CONN, DMA_FLOOR + 2 * CONN - 1);
    assert(jetkvm_memory_policy_reserve_tls("mqtt-test", &other));
    s_video_rebuild.active = true;
    s_video_rebuild.working_set_bytes = 1048576;
    current = refusal("dma-floor");
    assert(current.active_reservations == 1 && current.reserved_internal == CONN &&
           current.reserved_dma == CONN && current.denied == 1);
    assert(delays == JETKVM_MEMORY_TLS_WAIT_MS / JETKVM_MEMORY_TLS_RETRY_MS);
    delays = 0;
    release_at = &other;
    release_at_delay = 3;
    check_status("");
    current = sample("admitted");
    assert(delays == 3 && current.denied == 1 && current.active_reservations == 0);
    assert(current.released == 1 && !timer_runs && active_slots() == 0);
    assert(s_video_rebuild_blocked_materializations == 0);
    s_video_rebuild.working_set_bytes = 0;

    reset();
    for (size_t i = 0; i < JETKVM_MEMORY_RESERVATION_SLOTS; ++i) s_reservations[i].active = true;
    assert(refusal("no-slot").active_reservations == JETKVM_MEMORY_RESERVATION_SLOTS);

    /* Modeled pressure only. No VPN traffic or physical SD bus on the host. */
    reset();
    check_status("");
    allocate(16384);
    check_status("");
    jetkvm_memory_policy_request_t peer = {
        .psram_bytes = 1835008, .psram_largest_block = 1048576, .storage_ingress_bytes = 262144,
    };
    assert(jetkvm_memory_policy_reserve("webrtc-peer", &peer, &other));
    check_status("");
    const uint32_t cache = 2 * 128 * 1024;
    memory.psram_free -= cache;
    check_status("");
    current = sample("admitted");
    assert(current.released == 4 && current.active == 0 && current.active_reservations == 1);
    assert(current.reserved_psram == peer.psram_bytes && current.psram_free == memory.psram_free);
    memory.psram_free = JETKVM_MEMORY_PSRAM_ADMISSION_FLOOR_BYTES + peer.psram_bytes - 1;
    refusal("psram-floor");
    memory.psram_free += cache;
    check_status("");
    memory.psram_largest = peer.psram_largest_block - 1;
    refusal("psram-block");
    jetkvm_memory_policy_release(&other);
    check_status("");
    assert(active_slots() == 0 && !timer_runs);

    reset();
    ota_http_guard_t a, b;
    assert(http_guard_init(&a, "http://test.invalid", false) == ESP_ERR_INVALID_STATE);
    assert(!jetkvm_memory_policy_get_ota_admission(&current));
    assert(http_guard_init(&a, "https://test.invalid", false) == ESP_OK);
    assert(http_guard_init(&b, "https://test.invalid", true) == ESP_OK);
    current = sample("admitted");
    assert(current.active == 2 && current.requested_bytes == CONNECTION + QUEUE);
    assert(jetkvm_memory_policy_download_connected(&b.memory));
    ota_http_guard_t stale = a;
    http_guard_done(&a);
    http_guard_done(&stale);
    assert(sample("admitted").active == 1);
    http_guard_done(&b);
    current = sample("admitted");
    assert(current.active == 0 && current.released == 2 && !timer_runs && active_slots() == 0);
    puts("OTA metadata: floor, fragmentation, wait, recovery, modeled VPN/peer/SD, cleanup: PASS");
}
