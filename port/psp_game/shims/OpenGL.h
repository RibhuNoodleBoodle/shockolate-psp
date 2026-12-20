#ifndef SHOCKOLATE_PSP_GAME_NO_OPENGL_H
#define SHOCKOLATE_PSP_GAME_NO_OPENGL_H

#include <stdbool.h>
#include "3d.h"

static inline bool use_opengl(void) { return false; }
static inline bool can_use_opengl(void) { return false; }
static inline bool should_opengl_swap(void) { return false; }
static inline void toggle_opengl(void) {}
static inline int init_opengl(void) { return 0; }
static inline void opengl_change_palette(void) {}
static inline void opengl_start_frame(void) {}
static inline void opengl_end_frame(void) {}
static inline void opengl_set_viewport(int x, int y, int width, int height) {
    (void)x; (void)y; (void)width; (void)height;
}
static inline int opengl_draw_tmap(int n, g3s_phandle *vp, grs_bitmap *bm) {
    (void)n; (void)vp; (void)bm; return 0;
}
static inline int opengl_light_tmap(int n, g3s_phandle *vp, grs_bitmap *bm) {
    (void)n; (void)vp; (void)bm; return 0;
}
static inline int opengl_bitmap(grs_bitmap *bm, int n, grs_vertex **vpl, grs_tmap_info *ti) {
    (void)bm; (void)n; (void)vpl; (void)ti; return 0;
}
static inline int opengl_draw_poly(long c, int n_verts, g3s_phandle *p, char gour_flag) {
    (void)c; (void)n_verts; (void)p; (void)gour_flag; return 0;
}
static inline void opengl_clear_texture_cache(void) {}
static inline void opengl_cache_wall_texture(int idx, int size, grs_bitmap *bm) {
    (void)idx; (void)size; (void)bm;
}
static inline void opengl_set_stencil(int val) { (void)val; }
static inline void opengl_begin_stars(void) {}
static inline void opengl_draw_star(float x, float y, int c, int aa) {
    (void)x; (void)y; (void)c; (void)aa;
}
static inline void opengl_end_stars(void) {}
static inline void opengl_begin_sensaround(int mode) { (void)mode; }
static inline void opengl_end_sensaround(void) {}

#endif
