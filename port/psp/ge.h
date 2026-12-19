#ifndef SHOCKOLATE_PORT_PSP_GE_H
#define SHOCKOLATE_PORT_PSP_GE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_GE_SCREEN_W 480
#define PORT_GE_SCREEN_H 272
#define PORT_GE_BUF_STRIDE 512
#define PORT_GE_VRAM_SIZE (2u * 1024u * 1024u)
#define PORT_GE_LIST_ALIGN 64u
#define PORT_GE_MIN_LIST_BYTES (64u * 1024u)
#define PORT_GE_DEFAULT_LIST_BYTES (256u * 1024u)

typedef enum PortGeStatus {
    PORT_GE_OK = 0,
    PORT_GE_ERR_INVALID = -1,
    PORT_GE_ERR_ALIGNMENT = -2,
    PORT_GE_ERR_LIST_TOO_SMALL = -3,
    PORT_GE_ERR_VRAM_OVERFLOW = -4,
    PORT_GE_ERR_STATE = -5
} PortGeStatus;

typedef struct PortGeConfig {
    void *list_buf;
    size_t list_bytes;
    bool wait_vblank;
} PortGeConfig;

typedef struct PortGe {
    bool initialized;
    bool suspended;
    bool in_frame;
    bool wait_vblank;

    void *list_buf;
    size_t list_bytes;
    size_t last_list_used;
    size_t max_list_used;

    uintptr_t draw_vram_offset;
    uintptr_t disp_vram_offset;
    uintptr_t depth_vram_offset;
    size_t total_vram_bytes;

    uint32_t active_buf;
    uint32_t frame_count;
    uint32_t resume_count;
} PortGe;

int port_ge_init(PortGe *ge, const PortGeConfig *cfg);
int port_ge_begin(PortGe *ge, uint32_t clear_abgr);
int port_ge_draw_corner_markers(PortGe *ge, uint32_t tl_abgr, uint32_t tr_abgr,
                                uint32_t bl_abgr, uint32_t br_abgr);
int port_ge_finish(PortGe *ge);
int port_ge_fence(PortGe *ge);
int port_ge_swap(PortGe *ge);
int port_ge_suspend(PortGe *ge);
int port_ge_resume(PortGe *ge);
void port_ge_shutdown(PortGe *ge);

int port_ge_run_self_test(char *out_buf, size_t out_cap);

#ifdef __cplusplus
}
#endif

#endif // SHOCKOLATE_PORT_PSP_GE_H
