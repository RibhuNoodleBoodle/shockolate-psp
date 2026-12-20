#include "profile.h"
#include <pspgu.h>
#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void psp_boot_trace(const char *);

typedef struct {
    uint32_t elapsed, stage[PROF_STAGES], frames, draws;
    uint32_t intervals[360];
} Window;

static Window window;
static uint32_t previous, current[PROF_STAGES], display_time, display_frames;
static bool active, rendered;
static unsigned fps;

uint32_t profile_now(void) {
    return sceKernelGetSystemTimeLow();
}

void profile_add(enum ProfileStage stage, uint32_t start) {
    current[stage] += profile_now() - start;
    if (stage == PROF_RENDER)
        rendered = true;
}

static int compare_time(const void *a, const void *b) {
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return (x > y) - (x < y);
}

static void report(void) {
    unsigned n = window.frames;
    if (!n)
        return;
    qsort(window.intervals, n, sizeof(uint32_t), compare_time);
    unsigned tenths = (unsigned)(10000000ULL * n / window.elapsed);
    char line[200];
    snprintf(line, sizeof line,
             "perf frames=%u draws=%u fps=%u.%u us avg=%u p95=%u max=%u render=%u physics=%u submit=%u ge_wait=%u swap=%u",
             n, (unsigned)window.draws, tenths / 10, tenths % 10,
             (unsigned)(window.elapsed / n), (unsigned)window.intervals[(95 * n - 1) / 100],
             (unsigned)window.intervals[n - 1], (unsigned)(window.stage[PROF_RENDER] / n),
             (unsigned)(window.stage[PROF_PHYSICS] / n), (unsigned)(window.stage[PROF_SUBMIT] / n),
             (unsigned)(window.stage[PROF_FENCE] / n), (unsigned)(window.stage[PROF_SWAP] / n));
    psp_boot_trace(line);
    memset(&window, 0, sizeof window);
}

// Sample successful swaps only. Unsigned differences tolerate the PSP timer wrapping.
void profile_frame(bool playing) {
    uint32_t now = profile_now(), dt = now - previous;
    if (!playing || !active || dt > 2000000) {
        report();
        display_time = display_frames = fps = 0;
    } else if (dt) {
        display_time += dt;
        ++display_frames;
        if (display_time >= 500000) {
            fps = (display_frames * 1000000u + display_time / 2) / display_time;
            display_frames = display_time = 0;
        }
        window.intervals[window.frames++] = dt;
        window.elapsed += dt;
        window.draws += rendered;
        for (int i = 0; i < PROF_STAGES; ++i)
            window.stage[i] += current[i];
        if (window.elapsed >= 5000000 || window.frames == sizeof window.intervals / sizeof *window.intervals)
            report();
    }
    previous = now;
    active = playing;
    rendered = false;
    memset(current, 0, sizeof current);
}

typedef struct {
    uint32_t color;
    int16_t x, y, z;
} Vertex;

// Six 3x5 glyphs drawn in one GE call, independent of the game palette.
void profile_overlay(void) {
    if (!active || !fps)
        return;
    static const uint8_t glyphs[][5] = {
        {7,5,5,5,7}, {2,6,2,2,7}, {7,1,7,4,7}, {7,1,7,1,7}, {5,5,7,1,1},
        {7,4,7,1,7}, {7,4,7,5,7}, {7,1,2,2,2}, {7,5,7,5,7}, {7,5,7,1,7},
        {7,4,6,4,4}, {7,5,7,4,4}, {7,4,7,1,7}
    };
    unsigned digits[] = {fps / 100 % 10, fps / 10 % 10, fps % 10, 10, 11, 12};
    int first = fps >= 100 ? 0 : fps >= 10 ? 1 : 2;
    Vertex *v = sceGuGetMemory((2 + 6 * 5 * 3 * 2) * sizeof(Vertex));
    if (!v)
        return;
    int n = 0;
    v[n++] = (Vertex){0xff101010, 3, 3, 0};
    v[n++] = (Vertex){0xff101010, 9 + (6 - first) * 8, 17, 0};
    for (int i = first; i < 6; i++) {
        for (int row = 0; row < 5; row++) {
            for (int col = 0; col < 3; col++) {
                if (!(glyphs[digits[i]][row] & (4 >> col)))
                    continue;
                int x = 5 + 8 * (i - first) + 2 * col + (i >= 3 ? 2 : 0);
                int y = 5 + 2 * row;
                v[n++] = (Vertex){0xffffffff, x, y, 0};
                v[n++] = (Vertex){0xffffffff, x + 2, y + 2, 0};
            }
        }
    }
    sceKernelDcacheWritebackRange(v, n * sizeof(Vertex));
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, n, NULL, v);
}
