#ifndef SHOCKOLATE_PORT_PSP_SCENE_H
#define SHOCKOLATE_PORT_PSP_SCENE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "port/psp/canvas.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PortScene {
    PortCanvas *sink_canvas;
    void *main_view;
    uint8_t *draw_backing;
    size_t draw_backing_bytes;
    int width;
    int height;
    bool fr_started;
    bool hud_enabled;
    uint32_t frames_rendered;
    uint32_t tmaps_sampled;
    bool initialized;
} PortScene;

int port_scene_init(PortScene *scene, PortCanvas *sink_canvas, int width, int height);
void port_scene_shutdown(PortScene *scene);

int port_scene_render_room(PortScene *scene, uint32_t view_flags, int yaw_fixang, bool enable_hud,
                           uint32_t *out_crc32);
int port_scene_render_overlap(PortScene *scene, int inset_x, int inset_y, int inset_w, int inset_h,
                              int yaw_fixang, uint32_t *out_crc32);
int port_scene_test_camera_alloc(int width, int height, int fov, bool simulate_oom);

int port_scene_run_self_test(bool present_on_ge, char *out_buf, size_t out_cap);

#ifdef __cplusplus
}
#endif

#endif // SHOCKOLATE_PORT_PSP_SCENE_H
