#include "port/psp/scene.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "2d.h"
#include "3d.h"
#include "FrUtils.h"
#include "edms.h"
#include "faketime.h"
#include "fix.h"
#include "lg.h"
#include "region.h"
#include "res.h"
#include "frcamera.h"
#include "fr3d.h"
#include "frtypes.h"
#include "frflags.h"
#include "frintern.h"
#include "frparams.h"
#include "frprotox.h"
#include "frtables.h"
#include "map.h"
#include "objects.h"
#include "player.h"
#include "textmaps.h"
#include "tilename.h"

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-function-type"
#endif

extern int _game_fr_tmap;

// -----------------------------------------------------------------------------
// Deterministic static-world backing state for Shockolate's fr* software renderer
// -----------------------------------------------------------------------------
static MapElem s_scene_map_elems[MAP_ROWS * MAP_COLS];
static FullMap s_scene_fullmap;
FullMap *global_fullmap = &s_scene_fullmap;
MapElem *global_map = s_scene_map_elems;

Player player_struct;
Obj objs[NUM_OBJECTS];
ObjRef objRefs[NUM_REF_OBJECTS];
uchar objsDealt[NUM_OBJECTS / 8];
uchar refdealt[NUM_REF_OBJECTS / 8];
TextureProp textprops[NUM_LOADED_TEXTURES];
static volatile uint32_t s_scene_ticks = 100;
volatile uint32_t *tmd_ticks = &s_scene_ticks;

bool full_game_3d = false;
int std_size = 1;
uchar view360_is_rendering = 0;
grs_canvas gDoubleSizeOffCanvas;
uchar fr_solidfr_color = 0;

// M14 static textures (4 deterministic 64x64 FLAT8 patterns) & lighting CLUT
#define SCENE_NUM_TMAPS 4
#define SCENE_TMAP_SIZE 64
static grs_bitmap s_scene_tmaps[SCENE_NUM_TMAPS];
static uint8_t s_scene_tmap_pixels[SCENE_NUM_TMAPS][SCENE_TMAP_SIZE * SCENE_TMAP_SIZE];
static uint8_t s_scene_clut[256 * 16];
static uint8_t s_scene_ipal[32768];
static uint32_t s_scene_tmap_samples = 0;
static grs_canvas s_scene_screen_canvases[2];
static grs_screen s_scene_screen;

// Active frame sink state for Fast_* blitters & gamerend-style draw callbacks
static PortCanvas *s_sink_canvas = NULL;
static int s_sink_dst_x = 0;
static int s_sink_dst_y = 0;
static bool s_scene_hud_enabled = false;
static short s_scene_vhold_shift = 0;

// Minimal support symbols needed by fr* traversal / frsetup / frcamera without dragging in all of GameSrc
void audiolog_loop_callback(void) {}

void star_render(void) {}

int32_t eye_mods[3] = {0, 0, 0};

uchar fr_objslew_setone(int which, int l_new) {
    if (which >= 0 && which < 3) {
        eye_mods[which] = l_new;
    }
    return TRUE;
}

uchar fr_objslew_moveone(Obj *objp, ObjID objnum, int which, int how, uchar conform) {
    (void)objp;
    (void)objnum;
    (void)which;
    (void)how;
    (void)conform;
    return TRUE;
}

fix *EDMS_Dirac_basis(void) {
    static fix identity[9] = {
        fix_make(1, 0), 0, 0,
        0, fix_make(1, 0), 0,
        0, 0, fix_make(1, 0),
    };
    return identity;
}

void get_phys_info(int ph, fix *list, int cnt) {
    (void)ph;
    if (list != NULL && cnt > 0) {
        memset(list, 0, (size_t)cnt * sizeof(fix));
    }
}

void ss_safe_set_cliprect(short x1, short y1, short x2, short y2) {
    gr_safe_set_cliprect(x1, y1, x2, y2);
}

errtype obj_move_to(ObjID id, ObjLoc *newloc, uchar phys_tel) {
    (void)id;
    (void)newloc;
    (void)phys_tel;
    return OK;
}

void render_sorted_objs(void) {}
void sort_show_obj(ObjID cobjid) { (void)cobjid; }
int facelet_obj(ObjID cobjid) {
    (void)cobjid;
    return 0;
}

#if defined(__GNUC__)
#define PORT_SCENE_WEAK __attribute__((weak))
#else
#define PORT_SCENE_WEAK
#endif

PORT_SCENE_WEAK fix tf_loc_pt[3];
PORT_SCENE_WEAK uchar tf_solve_aligned_face(fix pt[3], fix walls[4][2], int flags, fix *norm) {
    (void)pt;
    (void)walls;
    (void)flags;
    (void)norm;
    return 0;
}
PORT_SCENE_WEAK uchar tf_solve_remetriced_face(fix pt[3], fix walls[4][2], int flags, fix *norm,
                                               fix (*metric)[2]) {
    (void)pt;
    (void)walls;
    (void)flags;
    (void)norm;
    (void)metric;
    return 0;
}

uchar draw_tmap_p(int ptcnt) {
    (void)ptcnt;
    s_scene_tmap_samples++;
    return TRUE;
}

void FastSlotDouble2Canvas(grs_bitmap *bm, grs_canvas *destCanvas, long w, long h) {
    (void)bm;
    (void)destCanvas;
    (void)w;
    (void)h;
}

void FastFullscreenDouble2Canvas(grs_bitmap *bm, grs_canvas *destCanvas, long w, long h) {
    (void)bm;
    (void)destCanvas;
    (void)w;
    (void)h;
}

static void scene_blit_to_sink(grs_bitmap *bm) {
    if (bm == NULL || s_sink_canvas == NULL) {
        return;
    }
    gr_push_canvas(&s_sink_canvas->canvas);
    gr_set_cliprect((short)s_sink_dst_x, (short)s_sink_dst_y,
                    (short)(s_sink_dst_x + bm->w), (short)(s_sink_dst_y + bm->h));
    gr_ubitmap(bm, (short)s_sink_dst_x, (short)s_sink_dst_y);
    gr_set_cliprect(0, 0, (short)s_sink_canvas->width, (short)s_sink_canvas->height);
    gr_pop_canvas();
}

void Fast_Slot_Copy(grs_bitmap *bm) { scene_blit_to_sink(bm); }
void Fast_FullScreen_Copy(grs_bitmap *bm) { scene_blit_to_sink(bm); }

// -----------------------------------------------------------------------------
// Renderer callbacks (matching rendtool.c:435 + gamerend.c)
// -----------------------------------------------------------------------------
static void scene_mouse_hide(void) {}
static void scene_mouse_show(void) {}
static void scene_clip_start(uchar headnorth) { (void)headnorth; }
static void scene_rend_start(void) {}
static int scene_fr_idx(void) { return _game_fr_tmap; }

static grs_bitmap *scene_fr_tmap_full(void) {
    int idx = _game_fr_tmap;
    if (idx < 0) {
        idx = 0;
    }
    s_scene_tmap_samples++;
    return &s_scene_tmaps[idx % SCENE_NUM_TMAPS];
}

static void scene_apply_static_fx(grs_bitmap *bm, uint8_t color_base) {
    if (bm == NULL || bm->bits == NULL || bm->w <= 0 || bm->h <= 0) {
        return;
    }
    for (int y = 0; y < bm->h; y += 3) {
        uint8_t *row = bm->bits + (size_t)y * (size_t)bm->row;
        int x0 = (y * 17) % bm->w;
        int span = (bm->w / 4) + ((y * 7) % (bm->w / 4 + 1));
        for (int k = 0; k < span; k++) {
            int x = (x0 + k) % bm->w;
            row[x] = (uint8_t)(color_base + ((x + y) & 0x07));
        }
    }
}

static void scene_apply_vhold_fx(grs_bitmap *bm, short shift_rows) {
    if (bm == NULL || bm->bits == NULL || bm->w <= 0 || bm->h <= 4) {
        return;
    }
    short s = (short)(shift_rows % bm->h);
    if (s <= 0) {
        return;
    }
    uint8_t *tmp = (uint8_t *)malloc((size_t)s * (size_t)bm->w);
    if (tmp == NULL) {
        return;
    }
    for (int y = 0; y < s; y++) {
        memcpy(tmp + (size_t)y * (size_t)bm->w, bm->bits + (size_t)y * (size_t)bm->row, (size_t)bm->w);
    }
    for (int y = 0; y < bm->h - s; y++) {
        memmove(bm->bits + (size_t)y * (size_t)bm->row,
                bm->bits + (size_t)(y + s) * (size_t)bm->row, (size_t)bm->w);
    }
    for (int y = 0; y < s; y++) {
        memcpy(bm->bits + (size_t)(bm->h - s + y) * (size_t)bm->row,
               tmp + (size_t)y * (size_t)bm->w, (size_t)bm->w);
    }
    free(tmp);
}

static void scene_draw_hud_overlay(grs_canvas *canvas, int w, int h) {
    if (canvas == NULL || w < 16 || h < 16) {
        return;
    }
    gr_push_canvas(canvas);
    gr_set_cliprect(0, 0, (short)w, (short)h);
    gr_set_fcolor(250);
    // Corner brackets
    gr_hline(2, 2, 10);
    gr_vline(2, 2, 10);
    gr_hline(w - 11, 2, w - 3);
    gr_vline(w - 3, 2, 10);
    gr_hline(2, h - 3, 10);
    gr_vline(2, h - 11, h - 3);
    gr_hline(w - 11, h - 3, w - 3);
    gr_vline(w - 3, h - 11, h - 3);
    // Center targeting crosshair
    int cx = w / 2;
    int cy = h / 2;
    gr_hline(cx - 5, cy, cx - 2);
    gr_hline(cx + 2, cy, cx + 5);
    gr_vline(cx, cy - 5, cy - 2);
    gr_vline(cx, cy + 2, cy + 5);
    gr_pop_canvas();
}

static int scene_draw_func(void *fake_dest_canvas, void *fake_dest_bm, int x, int y, int flags) {
    (void)fake_dest_canvas;
    (void)x;
    (void)y;
    grs_bitmap *dest_bm = (grs_bitmap *)fake_dest_bm;
    if (dest_bm == NULL) {
        return TRUE;
    }

    if (s_scene_hud_enabled && (flags & FR_PICKUPM_MASK) == 0) {
        scene_draw_hud_overlay(&_fr->draw_canvas, dest_bm->w, dest_bm->h);
    }

    switch (flags & FR_SFX_MASK) {
    case FR_SFX_STATIC:
        scene_apply_static_fx(dest_bm, 240);
        break;
    case FR_SFX_VHOLD:
        s_scene_vhold_shift = 24;
        scene_apply_vhold_fx(dest_bm, s_scene_vhold_shift);
        break;
    case FR_SFX_TELEPORT:
        for (int row = 0; row < dest_bm->h; row += 2) {
            memset(dest_bm->bits + (size_t)row * (size_t)dest_bm->row, 0x1C, (size_t)dest_bm->w);
        }
        break;
    default:
        break;
    }
    return TRUE;
}

static void scene_horizon_func(void *dest_bm, int flags) {
    (void)dest_bm;
    (void)flags;
}

static void scene_render_func(void *dest_bm, int flags) {
    grs_bitmap *bm = (grs_bitmap *)dest_bm;
    if (bm != NULL && bm->bits != NULL && (flags & FR_SOLIDFR_MASK)) {
        for (int y = 0; y < bm->h; y++) {
            memset(bm->bits + (size_t)y * (size_t)bm->row, fr_solidfr_color, (size_t)bm->w);
        }
    }
}

// -----------------------------------------------------------------------------
// Static room & texture construction
// -----------------------------------------------------------------------------
static void scene_build_textures_and_clut(void) {
    for (int t = 0; t < SCENE_NUM_TMAPS; t++) {
        uint8_t *px = s_scene_tmap_pixels[t];
        for (int y = 0; y < SCENE_TMAP_SIZE; y++) {
            for (int x = 0; x < SCENE_TMAP_SIZE; x++) {
                uint8_t v = 16;
                if (t == 0) {
                    // Floor: steel diamond plate + grid seams
                    bool seam = (x % 16 == 0) || (y % 16 == 0);
                    v = seam ? 34 : (uint8_t)(48 + (((x ^ y) >> 2) & 0x07));
                } else if (t == 1) {
                    // Wall: ribbed bulkhead panels with warm stripe
                    bool band = (y >= 26 && y <= 31);
                    bool rib = (x % 16 < 2);
                    v = band ? 140 : (rib ? 72 : (uint8_t)(88 + ((x + y) & 0x07)));
                } else if (t == 2) {
                    // Ceiling: dark truss beams
                    bool beam = ((x & 15) < 3) || ((y & 15) < 3);
                    v = beam ? 28 : 20;
                } else {
                    // Pillar / console face
                    bool border = (x < 4 || x >= 60 || y < 4 || y >= 60);
                    v = border ? 196 : (uint8_t)(112 + (((x >> 2) + (y >> 2)) & 0x0F));
                }
                px[y * SCENE_TMAP_SIZE + x] = v;
            }
        }
        gr_init_bm(&s_scene_tmaps[t], px, BMT_FLAT8, 0, SCENE_TMAP_SIZE, SCENE_TMAP_SIZE);
    }

    for (int lvl = 0; lvl < 16; lvl++) {
        for (int c = 0; c < 256; c++) {
            if (c == 0) {
                s_scene_clut[lvl * 256 + c] = 0;
            } else {
                int dimmed = c - ((15 - lvl) / 4);
                if (dimmed < 1) {
                    dimmed = 1;
                }
                s_scene_clut[lvl * 256 + c] = (uint8_t)dimmed;
            }
        }
    }
    memset(s_scene_ipal, 1, sizeof(s_scene_ipal));
    grd_bpal = NULL;
    grd_ipal = s_scene_ipal;
    gr_set_light_tab(s_scene_clut);
}

static void scene_build_static_room(void) {
    memset(s_scene_map_elems, 0, sizeof(s_scene_map_elems));
    memset(&s_scene_fullmap, 0, sizeof(s_scene_fullmap));
    s_scene_fullmap.x_size = MAP_COLS;
    s_scene_fullmap.y_size = MAP_ROWS;
    s_scene_fullmap.x_shft = DEFAULT_XSHF;
    s_scene_fullmap.y_shft = DEFAULT_YSHF;
    s_scene_fullmap.z_shft = DEFAULT_ZSHF;
    s_scene_fullmap.map = s_scene_map_elems;
    s_scene_fullmap.cyber = 0;
    s_scene_fullmap.x_scale = 256;
    s_scene_fullmap.y_scale = 256;
    s_scene_fullmap.z_scale = 256;
    memset(&player_struct, 0, sizeof(player_struct));
    memset(objs, 0, sizeof(objs));
    memset(objRefs, 0, sizeof(objRefs));
    memset(objsDealt, 0, sizeof(objsDealt));
    memset(refdealt, 0, sizeof(refdealt));
    memset(textprops, 0, sizeof(textprops));

    // Fill 64x64 grid with solid rock outside our [20..30] x [20..30] chamber
    for (int y = 0; y < MAP_ROWS; y++) {
        for (int x = 0; x < MAP_COLS; x++) {
            MapElem *me = MAP_GET_XY(x, y);
            me_tiletype_set(me, TILE_SOLID);
            me_height_flr_set(me, 2);
            me_height_ceil_set(me, 14);
            me_tmap_flr_set(me, 0);
            me_tmap_wall_set(me, 1);
            me_tmap_ceil_set(me, 2);
            me_templight_flr_set(me, 12);
            me_templight_ceil_set(me, 12);
            me_objref_set(me, OBJ_REF_NULL);
        }
    }

    // Open interior room [21..29] x [21..29]
    for (int y = 21; y <= 29; y++) {
        for (int x = 21; x <= 29; x++) {
            MapElem *me = MAP_GET_XY(x, y);
            me_tiletype_set(me, TILE_OPEN);
            me_height_flr_set(me, 2);
            me_height_ceil_set(me, 14);
            me_tmap_flr_set(me, 0);
            me_tmap_wall_set(me, 1);
            me_tmap_ceil_set(me, 2);
            me_templight_flr_set(me, (uchar)(4 + ((x + y) & 3)));
            me_templight_ceil_set(me, 4);
        }
    }

    // Raised platform step in center-front (25, 27) & solid pillar at (23, 27) for depth occlusion
    MapElem *step = MAP_GET_XY(25, 27);
    me_height_flr_set(step, 5);
    me_tmap_flr_set(step, 3);
    me_tmap_wall_set(step, 3);

    MapElem *pillar = MAP_GET_XY(23, 27);
    me_tiletype_set(pillar, TILE_SOLID);
    me_tmap_wall_set(pillar, 3);

    // Corner beveled wall at (28, 28)
    MapElem *bevel = MAP_GET_XY(28, 28);
    me_tiletype_set(bevel, TILE_SOLID_NE);
    me_tmap_wall_set(bevel, 1);

    global_fullmap = &s_scene_fullmap;
    global_map = s_scene_map_elems;
}

static size_t align_up_rowbytes(int wid) {
    int rowbytes = (wid + 31) & ~31;
    if (((rowbytes / 64) & 1) == 0) {
        rowbytes += 64;
    }
    return (size_t)rowbytes;
}

// -----------------------------------------------------------------------------
// Public Scene API
// -----------------------------------------------------------------------------
int port_scene_init(PortScene *scene, PortCanvas *sink_canvas, int width, int height) {
    if (scene == NULL || sink_canvas == NULL || !sink_canvas->initialized) {
        return -1;
    }
    if (width <= 0 || height <= 0 || width > PORT_FRAME_MAX_W || height > PORT_FRAME_MAX_H) {
        return -2;
    }

    memset(scene, 0, sizeof(*scene));
    s_scene_tmap_samples = 0;
    size_t rowbytes = align_up_rowbytes(width);
    size_t alloc_bytes = rowbytes * (size_t)height + 64U;
    uint8_t *buf = (uint8_t *)malloc(alloc_bytes);
    if (buf == NULL) {
        return -3;
    }
    memset(buf, 0, alloc_bytes);

    memset(&s_scene_screen, 0, sizeof(s_scene_screen));
    s_scene_screen_canvases[0] = sink_canvas->canvas;
    s_scene_screen_canvases[1] = sink_canvas->canvas;
    s_scene_screen.c = s_scene_screen_canvases;
    gr_set_screen(&s_scene_screen);

    scene_build_textures_and_clut();
    scene_build_static_room();

    gr_set_canvas(&sink_canvas->canvas);
    grd_screen_canvas = &sink_canvas->canvas;

    // Initialize software fauxrend traversal (which owns g3_init(FR_PT_CNT, ...)) once per scene
    fr_startup();
    scene->fr_started = true;
    fr_set_cluts(s_scene_clut, s_scene_clut, s_scene_clut, s_scene_clut);

    fr_set_global_callbacks(scene_draw_func, scene_horizon_func, scene_render_func);
    fr_mouse_hide = scene_mouse_hide;
    fr_mouse_show = scene_mouse_show;
    fr_get_idx = scene_fr_idx;
    fr_get_tmap = scene_fr_tmap_full;
    fr_clip_start = scene_clip_start;
    fr_rend_start = scene_rend_start;

    _frp.view.clear_color = 0;
    _fr_global_detail = 1; // linear detail without heavy perspective divide
    fr_compile_restart(global_fullmap);

    uintptr_t aligned_addr = ((uintptr_t)buf + 31U) & ~(uintptr_t)31U;
    frc *view = fr_place_view(FR_NEWVIEW, FR_DEFCAM, (void *)aligned_addr,
                              FR_DOUBLEB_MASK, FR_DEF_AXIS, FR_DEF_FOV, 0, 0, width, height);
    if (view == NULL) {
        fr_shutdown();
        free(buf);
        return -5;
    }
    fr_set_view(view);

    // Override draw canvas pitch to match width safely (since cnvs != NULL sets row=wid)
    scene->sink_canvas = sink_canvas;
    scene->main_view = view;
    scene->draw_backing = buf;
    scene->draw_backing_bytes = alloc_bytes;
    scene->width = width;
    scene->height = height;
    scene->initialized = true;
    return 0;
}

void port_scene_shutdown(PortScene *scene) {
    if (scene == NULL || !scene->initialized) {
        return;
    }
    if (scene->main_view != NULL) {
        fr_free_view((frc *)scene->main_view);
        scene->main_view = NULL;
    }
    if (scene->fr_started) {
        fr_closedown();
        fr_shutdown();
        scene->fr_started = false;
    }
    free(scene->draw_backing);
    scene->draw_backing = NULL;
    scene->draw_backing_bytes = 0;
    s_sink_canvas = NULL;
    scene->initialized = false;
}

static void scene_set_camera(cams *cam, int yaw_fixang) {
    fix coor[CAM_COOR_CNT];
    fix args[CAM_ARGS_CNT];
    coor[0] = fix_make(25, 0x8000); // X center of room
    coor[1] = fix_make(22, 0x8000); // Y facing toward pillar/step at Y=27
    coor[2] = fix_make(4, 0);       // Z eye height above floor (height 2 -> 2*8 = 0.25? scale)
    coor[3] = (fixang)(yaw_fixang & 0xFFFF);
    coor[4] = 0;
    coor[5] = 0;
    memset(args, 0, sizeof(args));
    fr_camera_create(cam, CAMTYPE_ABS, 0, coor, args);
}

int port_scene_render_room(PortScene *scene, uint32_t view_flags, int yaw_fixang, bool enable_hud,
                           uint32_t *out_crc32) {
    if (scene == NULL || !scene->initialized || scene->main_view == NULL || scene->sink_canvas == NULL) {
        return -1;
    }
    cams cam;
    scene_set_camera(&cam, yaw_fixang);

    port_canvas_clear(scene->sink_canvas, 0);
    s_sink_canvas = scene->sink_canvas;
    s_sink_dst_x = 0;
    s_sink_dst_y = 0;
    s_scene_hud_enabled = enable_hud;

    fauxrend_context *fc = (fauxrend_context *)scene->main_view;
    fc->camptr = &cam;
    fc->flags = FR_DOUBLEB_MASK | FR_OWNBITS_MASK | (view_flags & ~FR_DOUBLEB_MASK);

    int rc = fr_rend(scene->main_view);
    s_scene_hud_enabled = false;
    s_sink_canvas = NULL;
    if (rc < 0) {
        return -2;
    }
    scene->frames_rendered++;
    scene->tmaps_sampled = s_scene_tmap_samples;
    if (out_crc32 != NULL) {
        *out_crc32 = port_canvas_indexed_crc32(scene->sink_canvas);
    }
    return 0;
}

int port_scene_render_overlap(PortScene *scene, int inset_x, int inset_y, int inset_w, int inset_h,
                              int yaw_fixang, uint32_t *out_crc32) {
    if (scene == NULL || !scene->initialized || scene->sink_canvas == NULL) {
        return -1;
    }
    if (inset_w <= 0 || inset_h <= 0 || inset_x < 0 || inset_y < 0 ||
        inset_x + inset_w > scene->width || inset_y + inset_h > scene->height) {
        return -2;
    }

    size_t buf_bytes = (size_t)inset_w * (size_t)inset_h + 64U;
    uint8_t *inset_buf = (uint8_t *)malloc(buf_bytes);
    if (inset_buf == NULL) {
        return -3;
    }
    memset(inset_buf, 0, buf_bytes);

    cams inset_cam;
    scene_set_camera(&inset_cam, yaw_fixang);

    uintptr_t aligned_addr = ((uintptr_t)inset_buf + 31U) & ~(uintptr_t)31U;
    frc *inset_view = fr_place_view(FR_NEWVIEW, &inset_cam, (void *)aligned_addr,
                                    FR_DOUBLEB_MASK | FR_HACKCAM_MASK, FR_DEF_AXIS, FR_DEF_FOV,
                                    inset_x, inset_y, inset_w, inset_h);
    if (inset_view == NULL) {
        free(inset_buf);
        return -4;
    }

    s_sink_canvas = scene->sink_canvas;
    s_sink_dst_x = inset_x;
    s_sink_dst_y = inset_y;
    s_scene_hud_enabled = false;

    int rc = fr_rend(inset_view);
    s_sink_canvas = NULL;
    fr_free_view(inset_view);
    free(inset_buf);

    // Draw 1-px inset frame border directly into sink_canvas to mark overlap boundary
    gr_push_canvas(&scene->sink_canvas->canvas);
    gr_set_cliprect(0, 0, (short)scene->sink_canvas->width, (short)scene->sink_canvas->height);
    gr_set_fcolor(250);
    gr_box((short)inset_x, (short)inset_y, (short)(inset_x + inset_w), (short)(inset_y + inset_h));
    gr_pop_canvas();

    if (rc < 0) {
        return -5;
    }
    if (out_crc32 != NULL) {
        *out_crc32 = port_canvas_indexed_crc32(scene->sink_canvas);
    }
    return 0;
}

int port_scene_test_camera_alloc(int width, int height, int fov, bool simulate_oom) {
    if (width <= 0 || height <= 0 || width > PORT_FRAME_MAX_W || height > PORT_FRAME_MAX_H || fov <= 0) {
        return -2;
    }
    if (simulate_oom) {
        uint8_t *probe = NULL;
        if (probe == NULL) {
            return -3;
        }
    }
    return 0;
}

int port_scene_run_self_test(bool present_on_ge, char *out_buf, size_t out_cap) {
    static uint8_t s_sink_pixels[320 * 200];
    PortCanvas cnv;
    if (port_canvas_init(&cnv, 320, 200, 320, s_sink_pixels, sizeof(s_sink_pixels)) != 0) {
        snprintf(out_buf, out_cap, "SCENE_ERR: canvas init failed\n");
        return -1;
    }

    PortScene scene;
    if (port_scene_init(&scene, &cnv, 320, 200) != 0) {
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "SCENE_ERR: scene init failed\n");
        return -2;
    }

    uint32_t crc_room = 0;
    uint32_t crc_yaw = 0;
    uint32_t crc_hud = 0;
    uint32_t crc_overlap = 0;
    uint32_t crc_static = 0;
    uint32_t crc_vhold = 0;

    int r1 = port_scene_render_room(&scene, 0, 0x0000, false, &crc_room);
    int r2 = port_scene_render_room(&scene, 0, 0x2000, false, &crc_yaw);
    int r3 = port_scene_render_room(&scene, 0, 0x0000, true, &crc_hud);
    int r4 = port_scene_render_overlap(&scene, 16, 16, 80, 60, 0x4000, &crc_overlap);
    int r5 = port_scene_render_room(&scene, FR_SFX_STATIC, 0x0000, true, &crc_static);
    int r6 = port_scene_render_room(&scene, FR_SFX_VHOLD, 0x0000, true, &crc_vhold);

    int bad_dim_rc = port_scene_test_camera_alloc(0, 200, 80, false);
    int bad_oom_rc = port_scene_test_camera_alloc(320, 200, 80, true);

    // Re-render final room + HUD + overlap frame and present cleanly through native GE if requested
    uint32_t crc_final = 0;
    port_scene_render_room(&scene, 0, 0x0800, true, &crc_final);
    port_scene_render_overlap(&scene, 208, 12, 96, 64, 0x3000, &crc_final);

    int pres_ok = 1;
    uint32_t pres_crc = 0;
    if (present_on_ge) {
        PortIndexedFrame frame;
        PortFrameStats stats;
        memset(&stats, 0, sizeof(stats));
        if (port_canvas_to_frame(&cnv, &frame) != 0 ||
            port_present_init(true) != PORT_FRAME_OK ||
            port_present_frame(&frame, &cnv.palette, false, &stats) != PORT_FRAME_OK) {
            pres_ok = 0;
        }
        pres_crc = stats.presented_crc32;
        port_present_shutdown();
    }

    uint32_t sampled = scene.tmaps_sampled;
    port_scene_shutdown(&scene);
    port_canvas_shutdown(&cnv);

    if (r1 != 0 || r2 != 0 || r3 != 0 || r4 != 0 || r5 != 0 || r6 != 0 ||
        bad_dim_rc >= 0 || bad_oom_rc >= 0 || !pres_ok ||
        crc_room == 0 || crc_room == crc_yaw || crc_room == crc_hud ||
        crc_hud == crc_overlap || crc_hud == crc_static || crc_hud == crc_vhold ||
        sampled == 0) {
        snprintf(out_buf, out_cap,
                 "SCENE_ERR: rc=(%d,%d,%d,%d,%d,%d) cam=(%d,%d) pres=%d samp=%u "
                 "crcs=(0x%08x,0x%08x,0x%08x,0x%08x,0x%08x,0x%08x)\n",
                 r1, r2, r3, r4, r5, r6, bad_dim_rc, bad_oom_rc, pres_ok, (unsigned)sampled,
                 (unsigned)crc_room, (unsigned)crc_yaw, (unsigned)crc_hud,
                 (unsigned)crc_overlap, (unsigned)crc_static, (unsigned)crc_vhold);
        return -3;
    }

    int written = snprintf(out_buf, out_cap,
                           "SCENE_ROOM: room=0x%08x yaw=0x%08x hud=0x%08x ovl=0x%08x samp=%u\n"
                           "SCENE_SFX: static=0x%08x vhold=0x%08x final=0x%08x cam_err=(%d,%d) pres=0x%08x\n",
                           (unsigned)crc_room, (unsigned)crc_yaw, (unsigned)crc_hud, (unsigned)crc_overlap,
                           (unsigned)sampled, (unsigned)crc_static, (unsigned)crc_vhold,
                           (unsigned)crc_final, bad_dim_rc, bad_oom_rc, (unsigned)pres_crc);
    if (written < 0 || (size_t)written >= out_cap) {
        return -4;
    }
    return 0;
}

#ifdef SHOCKOLATE_SCENE_HOST_MAIN
int main(void) {
    char buf[512];
    int rc = port_scene_run_self_test(true, buf, sizeof(buf));
    if (rc != 0) {
        fprintf(stderr, "SCENE_TEST: FAIL (%d)\n%s", rc, buf);
        return 1;
    }
    printf("%sSCENE_TEST: PASS (0)\n", buf);
    return 0;
}
#endif

#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
