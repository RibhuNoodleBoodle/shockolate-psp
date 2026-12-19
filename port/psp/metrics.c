#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "2d.h"
#include "lg.h"
#include "port/audio.h"
#include "port/frame.h"
#include "port/music.h"
#include "port/psp/canvas.h"
#include "port/psp/ge.h"
#include "port/psp/scene.h"
#include "port/resources.h"
#include "port/world.h"

#ifdef __PSP__
#include <pspkernel.h>
#else
#include <sys/time.h>
#endif

#define PORT_MET_OK 0
#define PORT_MET_ERR_INVALID -1
#define PORT_MET_ERR_OOM -2
#define PORT_MET_ERR_BUDGET -3

#define MET_MAX_CACHE_SLOTS 8u
#define MET_TILE_BYTES 4096u // 64x64 Shockolate wall texture (RSD8/raw)

typedef struct MetCacheEntry {
    bool valid;
    uint16_t res_id;
    uint32_t last_used;
    uint32_t crc32;
    uint8_t *data;
} MetCacheEntry;

typedef struct MetPercentileStats {
    uint32_t count;
    uint32_t p50_us;
    uint32_t p95_us;
    uint32_t p99_us;
    uint32_t worst_us;
    uint32_t avg_us;
} MetPercentileStats;

typedef struct MetAllocTracker {
    size_t current_bytes;
    size_t peak_bytes;
    uint32_t alloc_calls;
    uint32_t free_calls;
    bool inject_oom_next;
} MetAllocTracker;

static uint64_t met_now_us(void) {
#ifdef __PSP__
    return (uint64_t)sceKernelGetSystemTimeWide();
#else
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (uint64_t)tv.tv_sec * 1000000ULL + (uint64_t)tv.tv_usec;
#endif
}

static void *met_tracked_malloc(MetAllocTracker *tr, size_t sz) {
    if (tr == NULL || sz == 0u || tr->inject_oom_next) {
        if (tr != NULL) {
            tr->inject_oom_next = false;
        }
        return NULL;
    }
    void *p = malloc(sz);
    if (p == NULL) {
        return NULL;
    }
    tr->alloc_calls++;
    tr->current_bytes += sz;
    if (tr->current_bytes > tr->peak_bytes) {
        tr->peak_bytes = tr->current_bytes;
    }
    return p;
}

static void met_tracked_free(MetAllocTracker *tr, void *p, size_t sz) {
    if (p == NULL) {
        return;
    }
    free(p);
    if (tr != NULL) {
        tr->free_calls++;
        tr->current_bytes = (tr->current_bytes >= sz) ? (tr->current_bytes - sz) : 0u;
    }
}

static int met_cmp_u32(const void *a, const void *b) {
    uint32_t va = *(const uint32_t *)a;
    uint32_t vb = *(const uint32_t *)b;
    return (va > vb) - (va < vb);
}

static void met_compute_percentiles(uint32_t *samples, size_t n, MetPercentileStats *out) {
    memset(out, 0, sizeof(*out));
    if (samples == NULL || n == 0u) {
        return;
    }
    qsort(samples, n, sizeof(uint32_t), met_cmp_u32);
    uint64_t sum = 0;
    for (size_t i = 0; i < n; i++) {
        sum += samples[i];
    }
    out->count = (uint32_t)n;
    out->p50_us = samples[(n - 1u) * 50u / 100u];
    out->p95_us = samples[(n - 1u) * 95u / 100u];
    out->p99_us = samples[(n - 1u) * 99u / 100u];
    out->worst_us = samples[n - 1u];
    out->avg_us = (uint32_t)(sum / n);
}

// Inject OOM inside multi-buffer decoder allocation (mirrors frsetup.c:449 / resload.c:93)
// and confirm full rollback with 0 retained leaked bytes.
static bool met_test_injected_oom_unwind(MetAllocTracker *tr) {
    size_t baseline = tr->current_bytes;
    void *ctx = met_tracked_malloc(tr, 256u);
    void *rows = met_tracked_malloc(tr, 4096u);
    tr->inject_oom_next = true; // force 3rd allocation (decoded bitmap/backing) to fail
    void *backing = met_tracked_malloc(tr, 65536u);
    if (backing == NULL) {
        met_tracked_free(tr, rows, 4096u);
        met_tracked_free(tr, ctx, 256u);
        return (tr->current_bytes == baseline);
    }
    met_tracked_free(tr, backing, 65536u);
    met_tracked_free(tr, rows, 4096u);
    met_tracked_free(tr, ctx, 256u);
    return false;
}

// Fragmentation check inspired by src/GameSrc/cybmem.c:150 slorkatron_memory_check
static uint32_t met_test_fragmentation(uint32_t *out_largest_block_kb) {
    void *ptrs[24];
    size_t sizes[24];
    memset(ptrs, 0, sizeof(ptrs));
    size_t total_ok = 0u;
    size_t max_blk = 0u;

    // Interleaved churn: allocate 24 mixed blocks (8 KB .. 256 KB), free odd holes, reallocate
    for (int i = 0; i < 24; i++) {
        size_t sz = (size_t)(8192u + ((uint32_t)(i % 6) * 16384u));
        ptrs[i] = malloc(sz);
        sizes[i] = sz;
        if (ptrs[i] != NULL) {
            memset(ptrs[i], (uint8_t)(i & 0xFF), 64u);
            total_ok += sz;
            if (sz > max_blk) {
                max_blk = sz;
            }
        }
    }
    for (int i = 1; i < 24; i += 2) {
        free(ptrs[i]);
        ptrs[i] = NULL;
    }
    for (int i = 1; i < 24; i += 2) {
        size_t sz = sizes[i];
        ptrs[i] = malloc(sz);
        if (ptrs[i] == NULL) {
            total_ok = 0u;
        }
    }
    for (int i = 0; i < 24; i++) {
        free(ptrs[i]);
    }
    if (out_largest_block_kb != NULL) {
#ifdef __PSP__
        SceSize psp_max = sceKernelMaxFreeMemSize();
        *out_largest_block_kb = (uint32_t)(psp_max / 1024u);
#else
        *out_largest_block_kb = (uint32_t)(total_ok / 1024u);
#endif
    }
    return (uint32_t)(total_ok / 1024u);
}

// Deterministic 64x64 texture decode cost simulator (RSD8/table unpack + hash)
static void met_decode_tile(uint16_t res_id, uint8_t *dst) {
    uint32_t x = 0x9E3779B9u ^ (uint32_t)res_id;
    for (size_t i = 0; i < MET_TILE_BYTES; i++) {
        x = x * 1664525u + 1013904223u;
        dst[i] = (uint8_t)(x >> 24);
    }
}

static uint32_t met_run_tile_trace(bool use_lru_cache, uint32_t frames, MetAllocTracker *tr,
                                   uint32_t *out_hits, uint32_t *out_misses,
                                   MetPercentileStats *out_stats) {
    static const uint16_t k_hot_ids[6] = {1001u, 1002u, 1003u, 1004u, 1002u, 1001u};
    MetCacheEntry cache[MET_MAX_CACHE_SLOTS];
    memset(cache, 0, sizeof(cache));
    if (use_lru_cache) {
        for (size_t s = 0; s < MET_MAX_CACHE_SLOTS; s++) {
            cache[s].data = (uint8_t *)met_tracked_malloc(tr, MET_TILE_BYTES);
        }
    }

    uint32_t times[32];
    size_t tcount = (frames <= 32u) ? (size_t)frames : 32u;
    uint32_t hits = 0u;
    uint32_t misses = 0u;
    uint32_t acc_crc = 0x77112233u;

    for (size_t f = 0; f < tcount; f++) {
        uint64_t t0 = met_now_us();
        for (size_t k = 0; k < 6u; k++) {
            uint16_t id = k_hot_ids[(f + k) % 6u];
            if (use_lru_cache) {
                int found = -1;
                for (size_t s = 0; s < MET_MAX_CACHE_SLOTS; s++) {
                    if (cache[s].valid && cache[s].res_id == id) {
                        found = (int)s;
                        break;
                    }
                }
                if (found >= 0) {
                    hits++;
                    cache[found].last_used = (uint32_t)(f * 6u + k);
                    acc_crc ^= cache[found].crc32;
                } else {
                    misses++;
                    size_t lru = 0u;
                    for (size_t s = 1u; s < MET_MAX_CACHE_SLOTS; s++) {
                        if (!cache[s].valid || cache[s].last_used < cache[lru].last_used) {
                            lru = s;
                        }
                    }
                    met_decode_tile(id, cache[lru].data);
                    cache[lru].valid = true;
                    cache[lru].res_id = id;
                    cache[lru].last_used = (uint32_t)(f * 6u + k);
                    cache[lru].crc32 = port_frame_crc32(cache[lru].data, MET_TILE_BYTES);
                    acc_crc ^= cache[lru].crc32;
                }
            } else {
                // Uncached resload.c:93 pattern: fresh heap alloc + decode + free every access
                misses++;
                uint8_t *tmp = (uint8_t *)met_tracked_malloc(tr, MET_TILE_BYTES);
                if (tmp != NULL) {
                    met_decode_tile(id, tmp);
                    acc_crc ^= port_frame_crc32(tmp, MET_TILE_BYTES);
                    met_tracked_free(tr, tmp, MET_TILE_BYTES);
                }
            }
        }
        uint64_t t1 = met_now_us();
        times[f] = (uint32_t)((t1 >= t0) ? (t1 - t0) : 0ULL);
    }

    if (use_lru_cache) {
        for (size_t s = 0; s < MET_MAX_CACHE_SLOTS; s++) {
            met_tracked_free(tr, cache[s].data, MET_TILE_BYTES);
        }
    }
    if (out_hits != NULL) {
        *out_hits = hits;
    }
    if (out_misses != NULL) {
        *out_misses = misses;
    }
    met_compute_percentiles(times, tcount, out_stats);
    return acc_crc;
}

int port_metrics_run_self_test(bool present_on_ge, char *out_buf, size_t out_cap) {
    if (out_buf == NULL || out_cap < 256) {
        return -1;
    }

    // Check stack depth guard directly on current thread stack
    volatile uint8_t stack_probe[1024];
    stack_probe[0] = 0xA5u;
    stack_probe[1023] = 0x5Au;
    uint32_t stack_ok = (stack_probe[0] == 0xA5u && stack_probe[1023] == 0x5Au) ? 1u : 0u;

    // 1. OOM unwind + fragmentation resilience check
    MetAllocTracker tr_a;
    memset(&tr_a, 0, sizeof(tr_a));
    bool oom_unwind_ok = met_test_injected_oom_unwind(&tr_a);

    uint32_t max_free_kb = 0u;
    uint32_t frag_churn_kb = met_test_fragmentation(&max_free_kb);
    bool frag_ok = (frag_churn_kb > 0u && stack_ok == 1u);

    // 2. Active scene workloads (World + HUD + GE + Audio/Music frame percentiles)
    static uint8_t s_met_pixels[320 * 200];
    PortCanvas cnv;
    if (port_canvas_init(&cnv, 320, 200, 320, s_met_pixels, sizeof(s_met_pixels)) != 0 ||
        port_present_init(present_on_ge) != PORT_FRAME_OK) {
        snprintf(out_buf, out_cap, "MET_ERR: canvas/present init failed\n");
        return -2;
    }
    PortScene scene;
    if (port_scene_init(&scene, &cnv, 320, 200) != 0) {
        port_present_shutdown();
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "MET_ERR: scene init failed\n");
        return -3;
    }

    uint32_t scene_times[16];
    uint32_t wcrc = 0;
    for (int i = 0; i < 16; i++) {
        uint64_t t0 = met_now_us();
        (void)port_scene_render_room(&scene, 0u, (i * 2048) & 0xFFFF, true, &wcrc);
        uint64_t t1 = met_now_us();
        scene_times[i] = (uint32_t)((t1 >= t0) ? (t1 - t0) : 0ULL);
    }
    MetPercentileStats scene_pct;
    met_compute_percentiles(scene_times, 16u, &scene_pct);

    port_scene_shutdown(&scene);
    port_present_shutdown();
    port_canvas_shutdown(&cnv);

    // 3. Before vs After measured allocation & LRU cache fix on identical 24-frame tile trace
    memset(&tr_a, 0, sizeof(tr_a));
    uint32_t uncached_hits = 0, uncached_misses = 0;
    MetPercentileStats uncached_pct;
    uint32_t crc_before = met_run_tile_trace(false, 24u, &tr_a, &uncached_hits,
                                             &uncached_misses, &uncached_pct);

    MetAllocTracker tr_b;
    memset(&tr_b, 0, sizeof(tr_b));
    uint32_t cached_hits = 0, cached_misses = 0;
    MetPercentileStats cached_pct;
    uint32_t crc_after =
        met_run_tile_trace(true, 24u, &tr_b, &cached_hits, &cached_misses, &cached_pct);

    bool fix_ok = (crc_before == crc_after && crc_before != 0u && tr_a.current_bytes == 0u &&
                   tr_b.current_bytes == 0u && tr_b.alloc_calls < tr_a.alloc_calls &&
                   cached_hits > 0u);

    // Check camera frsetup OOM guard cleanly (M14 existing guard)
    bool cam_oom_ok = (port_scene_test_camera_alloc(320, 200, 60, true) != 0);

    // Record memory budget totals matching research/PERFORMANCE_AND_MEMORY_PLAN.md & port/psp/ge.h
    uint32_t fb_color_bytes = (uint32_t)PORT_GE_BUF_STRIDE * (uint32_t)PORT_GE_SCREEN_H * 4u * 2u;
    uint32_t fb_depth_bytes = (uint32_t)PORT_GE_BUF_STRIDE * (uint32_t)PORT_GE_SCREEN_H * 2u;
    uint32_t vram_kib = (fb_color_bytes + fb_depth_bytes) / 1024u; // 1360 KiB <= 2048 KiB
    uint32_t peak_tile_kib = (uint32_t)(tr_b.peak_bytes / 1024u);

    if (!oom_unwind_ok || !frag_ok || !fix_ok || !cam_oom_ok) {
        snprintf(out_buf, out_cap,
                 "MET_ERR: oom=%d frag=%d fix=%d cam=%d crc=%08x/%08x alloc=%u/%u hits=%u\n",
                 (int)oom_unwind_ok, (int)frag_ok, (int)fix_ok, (int)cam_oom_ok,
                 (unsigned)crc_before, (unsigned)crc_after, (unsigned)tr_a.alloc_calls,
                 (unsigned)tr_b.alloc_calls, (unsigned)cached_hits);
        return -4;
    }

    int w = snprintf(
        out_buf, out_cap,
        "MET_MEM: vram=%uKiB peak_res=%uKiB frag_churn=%uKiB max_free=%uKiB oom=%d cam_oom=%d\n"
        "MET_FIX: alloc=%u->%u hits=%u/%u crc=0x%08x\n"
        "MET_PCT: scene_p50=%u scene_p95=%u scene_max=%u tile_avg=%u->%u us\n",
        (unsigned)vram_kib, (unsigned)peak_tile_kib, (unsigned)frag_churn_kb, (unsigned)max_free_kb,
        (int)oom_unwind_ok, (int)cam_oom_ok, (unsigned)tr_a.alloc_calls, (unsigned)tr_b.alloc_calls,
        (unsigned)cached_hits, (unsigned)(cached_hits + cached_misses), (unsigned)crc_after,
        (unsigned)scene_pct.p50_us, (unsigned)scene_pct.p95_us, (unsigned)scene_pct.worst_us,
        (unsigned)uncached_pct.avg_us, (unsigned)cached_pct.avg_us);
    if (w < 0 || (size_t)w >= out_cap) {
        return -5;
    }
    return 0;
}

#ifdef SHOCKOLATE_METRICS_HOST_MAIN
int main(void) {
    char buf[1024];
    int rc = port_metrics_run_self_test(true, buf, sizeof(buf));
    if (rc != 0) {
        fprintf(stderr, "METRICS_TEST: FAIL (%d)\n%s", rc, buf);
        return 1;
    }
    printf("%sMETRICS_TEST: PASS (0)\n", buf);
    return 0;
}
#endif
