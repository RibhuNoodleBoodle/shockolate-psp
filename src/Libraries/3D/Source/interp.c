/*

Copyright (C) 2015-2018 Night Dive Studios, LLC.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.

*/
//
// $Source: r:/prj/lib/src/3d/RCS/interp.asm $
// $Revision: 1.19 $
// $Author: jaemz $
// $Date: 1994/10/13 20:51:43 $
//
// 3d object interpreter
//
// $Log: interp.asm $
// Revision 1.19  1994/10/13  20:51:43  jaemz
// Fixed lighting bug
//
// Revision 1.18  1994/09/20  13:34:36  jaemz
// Lighting
//
// Revision 1.14  1994/08/18  03:45:30  jaemz
// Added stereo to objects for real, reevals bsp tree
//
// Revision 1.13  1994/07/15  14:13:34  jaemz
// Added _view_position with an underscore to make it c readable
//
// Revision 1.12  1994/05/19  09:46:39  kevin
// g3_draw_tmap now uses watcom register parameter passing conventions.
//
// Revision 1.11  1994/02/08  20:46:17  kaboom
// Updated usage of gour_flag.
//
// Revision 1.10  1993/11/18  10:08:11  dc
// first set of debug setup for the interpreter
//
// Revision 1.9  1993/10/25  16:24:46  kaboom
// Changed call to polygon routine to use new calling convention.
//
// Revision 1.8  1993/10/02  09:27:49  kaboom
// Added vtext_tab.  Also updated texture map opcode to call the uv perspective
// mapper.
//
// Revision 1.7  1993/09/15  04:01:23  dc
// tmap interface, well, except there isnt a tmapper
//
// Revision 1.6  1993/08/10  22:54:13  dc
// add _3d.inc to includes
//
// Revision 1.5  1993/08/04  00:47:10  dc
// support for new interpreter opcodes
//
// Revision 1.4  1993/06/03  14:34:00  matt
// Removed int -> sfix conversion in defres_i & setshade
//
// Revision 1.3  1993/06/02  16:57:01  matt
// Gouraud polys handled differently: gouraud base now added at poly draw
// time, not point definition time.
//
// Revision 1.2  1993/05/27  18:11:46  matt
// Added getparms opcodes, and changed parameter passing scheme.
//
// Revision 1.1  1993/05/04  17:39:50  matt
// Initial revision
//
//

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "3d.h"
#include "GlobalV.h"
#include "lg.h"
#include "../../../../port/model_read.h"
//#include <String.h>
//#include <_stdarg.h>

// prototypes;
uchar *do_eof(uchar *);
uchar *do_jnorm(uchar *);
uchar *do_ldjnorm(uchar *);
uchar *do_ljnorm(uchar *);
uchar *do_lnres(uchar *);
uchar *do_multires(uchar *);
uchar *do_polyres(uchar *);
uchar *do_setcolor(uchar *);
uchar *do_sortnorm(uchar *);
uchar *do_debug(uchar *);
uchar *do_setshade(uchar *);
uchar *do_goursurf(uchar *);
uchar *do_x_rel(uchar *);
uchar *do_y_rel(uchar *);
uchar *do_z_rel(uchar *);
uchar *do_xy_rel(uchar *);
uchar *do_xz_rel(uchar *);
uchar *do_yz_rel(uchar *);
uchar *do_icall_p(uchar *);
uchar *do_icall_b(uchar *);
uchar *do_icall_h(uchar *);
uchar *do_sfcal(uchar *);
uchar *do_defres(uchar *);
uchar *do_defres_i(uchar *);
uchar *do_getparms(uchar *);
uchar *do_getparms_i(uchar *);
uchar *do_gour_p(uchar *);
uchar *do_gour_vc(uchar *);
uchar *do_getvcolor(uchar *);
uchar *do_getvscolor(uchar *);
uchar *do_rgbshades(uchar *);
uchar *do_draw_mode(uchar *);
uchar *do_getpcolor(uchar *);
uchar *do_getpscolor(uchar *);
uchar *do_scaleres(uchar *);
uchar *do_vpnt_p(uchar *);
uchar *do_vpnt_v(uchar *);
uchar *do_setuv(uchar *);
uchar *do_uvlist(uchar *);
uchar *do_tmap_op(uchar *);
uchar *do_dbg(uchar *);

extern int check_and_draw_common(long c, int n_verts, g3s_phandle *p);
extern int draw_poly_common(long c, int n_verts, g3s_phandle *p);
extern void g3_light_obj(g3s_phandle norm, g3s_phandle pos);

void interpreter_loop(uchar *object);

// globals
extern char gour_flag; // gour flag for actual polygon drawer

#define OP_EOF 0
#define OP_JNORM 1

#define n_ops 40
    void *opcode_table[n_ops] = {
        do_eof,        do_jnorm,     do_lnres,     do_multires,   do_polyres,    do_setcolor, do_sortnorm,
        do_debug,      do_setshade,  do_goursurf,  do_x_rel,      do_y_rel,      do_z_rel,    do_xy_rel,
        do_xz_rel,     do_yz_rel,    do_icall_p,   do_icall_b,    do_icall_h,    0,           do_sfcal,
        do_defres,     do_defres_i,  do_getparms,  do_getparms_i, do_gour_p,     do_gour_vc,  do_getvcolor,
        do_getvscolor, do_rgbshades, do_draw_mode, do_getpcolor,  do_getpscolor, do_scaleres, do_vpnt_p,
        do_vpnt_v,     do_setuv,     do_uvlist,    do_tmap_op,    do_dbg};

#define N_RES_POINTS 1000
#define PARM_DATA_SIZE 4 * 100

#define N_VCOLOR_ENTRIES 32
#define N_VPOINT_ENTRIES 32
#define N_VTEXT_ENTRIES 64

// This determines when we no longer reevaluate
// the bsp tree.  It corresponds to the tan of
// 7.12 degrees, which empirically seems fine
// we might have to set it lower some day if
// you see polygons drop out in stereo
#define STEREO_DIST_LIM = 0x2000

g3s_point *resbuf[N_RES_POINTS];
g3s_point *poly_buf[100];

// clang-format off
uchar _vcolor_tab[N_VCOLOR_ENTRIES] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};
g3s_point *_vpoint_tab[N_VPOINT_ENTRIES] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};
grs_bitmap *_vtext_tab[N_VTEXT_ENTRIES] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};
// clang-format on

// Separate runtime pointer handles from serialized parm_data integer bytes.
static g3s_point *parm_handle_tab[PARM_DATA_SIZE / 4];
static int32_t g_itrp_stack_parms[8];

// space for parms to objects
char parm_data[PARM_DATA_SIZE];

char _itrp_gour_flg = 0;
char _itrp_wire_flg = 0;
char _itrp_check_flg = 0;

#define ITRP_MAX_STEPS 4096U
#define ITRP_MAX_DEPTH 16U

static const uchar *g_itrp_base = NULL;
static size_t g_itrp_len = 0;
static int g_itrp_err = 0;
static uint16_t g_itrp_bad_op = 0;
static uint32_t g_itrp_steps = 0;
static uint32_t g_itrp_depth = 0;
static PortModelTrace *g_itrp_trace = NULL;

static bool itrp_need(const uchar *ptr, size_t need_bytes) {
    if (ptr == NULL) {
        g_itrp_err = -1;
        return false;
    }
    if (g_itrp_base != NULL &&
        !model_bytes_in_range((const uint8_t *)g_itrp_base, g_itrp_len, (const uint8_t *)ptr, need_bytes)) {
        g_itrp_err = -2;
        return false;
    }
    return true;
}

static uchar *itrp_fail(int err, uint16_t bad_op) {
    if (g_itrp_err == 0) {
        g_itrp_err = err;
        g_itrp_bad_op = bad_op;
    }
    return NULL;
}

static bool itrp_read_vec3(const uchar *ptr, g3s_vector *out) {
    if (!itrp_need(ptr, 12)) {
        return false;
    }
    out->gX = (fix)model_read_i32((const uint8_t *)ptr);
    out->gY = (fix)model_read_i32((const uint8_t *)(ptr + 4));
    out->gZ = (fix)model_read_i32((const uint8_t *)(ptr + 8));
    return true;
}

static bool itrp_res_slot(uint16_t idx) {
    if (idx >= N_RES_POINTS) {
        g_itrp_err = -3;
        return false;
    }
    return true;
}

static g3s_point *itrp_res_get(uint16_t idx) {
    if (idx >= N_RES_POINTS || resbuf[idx] == NULL) {
        g_itrp_err = -3;
        return NULL;
    }
    return resbuf[idx];
}

static uchar *itrp_branch_target(const uchar *base_op, int32_t rel, uint16_t cur_op) {
    if (rel == 0) {
        return itrp_fail(-4, cur_op);
    }
    const uchar *target = base_op + rel;
    if (!itrp_need(target, 2)) {
        return itrp_fail(-2, cur_op);
    }
    return (uchar *)target;
}

static void itrp_trace_poly(uint32_t fcolor, uint16_t count, const uchar *idx_bytes) {
    if (g_itrp_trace == NULL) {
        return;
    }
    uint32_t h = g_itrp_trace->poly_order_hash;
    if (h == 0) {
        h = 2166136261U;
    }
    h = (h ^ (fcolor & 0xffU)) * 16777619U;
    h = (h ^ (uint32_t)count) * 16777619U;
    for (uint16_t k = 0; k < count; ++k) {
        uint16_t idx = model_read_u16((const uint8_t *)(idx_bytes + ((size_t)k << 1)));
        h = (h ^ (uint32_t)idx) * 16777619U;
    }
    g_itrp_trace->polys_drawn++;
    g_itrp_trace->poly_order_hash = h;
}

static int itrp_apply_scale(short scale) {
    if (scale > 0) {
        _view_position.gX >>= scale;
        _view_position.gY >>= scale;
        _view_position.gZ >>= scale;
        return 0;
    }
    if (scale < 0) {
        int s = -scale;
        int temp;
        if (s >= 32) {
            return -5;
        }
        temp = (int)(((ulong)_view_position.gX) >> 16);
        if (((temp << s) & 0xffff0000) != 0)
            return -5;
        temp = (int)(((ulong)_view_position.gY) >> 16);
        if (((temp << s) & 0xffff0000) != 0)
            return -5;
        temp = (int)(((ulong)_view_position.gZ) >> 16);
        if (((temp << s) & 0xffff0000) != 0)
            return -5;

        _view_position.gX <<= s;
        _view_position.gY <<= s;
        _view_position.gZ <<= s;
    }
    return 0;
}

// MLA not used, - uchar 	*struct_ptr;

// c callable context setting routines

// takes ptr to object
// this is bullshit, man, takes ptr to object on the freakin' stack!
void g3_interpret_object(ubyte *object_ptr, ...) {
    int i, scale;
    va_list ap;

    if (object_ptr == NULL)
        return;

    // lighting stuff, params are on the stack
    // so don't sweat it
    // set fill type so 2d can light the thang
    if ((_g3d_light_type & (LT_SPEC | LT_DIFF)) != 0) {
        gr_set_fill_type(FILL_CLUT);
        if (_g3d_light_type == LT_DIFF)
            opcode_table[OP_JNORM] = &do_ldjnorm;
        else
            opcode_table[OP_JNORM] = &do_ljnorm;
    }

    // Capture scalar stack parms portably without raw stack pointer math.
    memset(g_itrp_stack_parms, 0, sizeof(g_itrp_stack_parms));
    va_start(ap, object_ptr);
    for (i = 0; i < 4; i++) {
        g_itrp_stack_parms[i] = (int32_t)va_arg(ap, int);
    }
    va_end(ap);

    // mark res points as free
    LG_memset(resbuf, 0, sizeof(resbuf));
    memset(parm_handle_tab, 0, sizeof(parm_handle_tab));

    g_itrp_base = NULL;
    g_itrp_len = 0;
    g_itrp_err = 0;
    g_itrp_bad_op = 0;
    g_itrp_steps = 0;
    g_itrp_depth = 0;
    g_itrp_trace = NULL;

    // scale view vector for scale
    scale = model_read_i16((const uint8_t *)(object_ptr - 2));
    if (itrp_apply_scale((short)scale) == 0) {
        interpreter_loop(object_ptr);
    }

    // free res points
    for (i = N_RES_POINTS - 1; i >= 0; i--)
        if (resbuf[i])
            freepnt(resbuf[i]);

    // set lighting back to how it was
    if ((_g3d_light_type & (LT_SPEC | LT_DIFF)) != 0) {
        gr_set_fill_type(FILL_NORM);
        opcode_table[OP_JNORM] = &do_jnorm;
    }
}

int g3_interpret_object_checked(const uint8_t *model_base, size_t model_bytes, PortModelTrace *out_trace) {
    int i;
    short scale;
    PortModelTrace local_trace;

    memset(&local_trace, 0, sizeof(local_trace));

    if (model_base == NULL || model_bytes < 4) {
        local_trace.status = -1;
        if (out_trace != NULL) {
            *out_trace = local_trace;
        }
        return -1;
    }

    if ((_g3d_light_type & (LT_SPEC | LT_DIFF)) != 0) {
        gr_set_fill_type(FILL_CLUT);
        if (_g3d_light_type == LT_DIFF)
            opcode_table[OP_JNORM] = &do_ldjnorm;
        else
            opcode_table[OP_JNORM] = &do_ljnorm;
    }

    memset(g_itrp_stack_parms, 0, sizeof(g_itrp_stack_parms));
    LG_memset(resbuf, 0, sizeof(resbuf));
    memset(parm_handle_tab, 0, sizeof(parm_handle_tab));

    g_itrp_base = (const uchar *)model_base;
    g_itrp_len = model_bytes;
    g_itrp_err = 0;
    g_itrp_bad_op = 0;
    g_itrp_steps = 0;
    g_itrp_depth = 0;
    g_itrp_trace = &local_trace;

    scale = model_read_i16(model_base);
    if (itrp_apply_scale(scale) != 0) {
        g_itrp_err = -5;
    } else {
        interpreter_loop((uchar *)(model_base + 2));
    }

    for (i = 0; i < 4; i++) {
        if (resbuf[i] != NULL) {
            local_trace.landmark_sx[i] = (int32_t)resbuf[i]->sx;
            local_trace.landmark_sy[i] = (int32_t)resbuf[i]->sy;
            local_trace.landmark_count = (uint32_t)(i + 1);
        }
    }

    for (i = N_RES_POINTS - 1; i >= 0; i--) {
        if (resbuf[i])
            freepnt(resbuf[i]);
    }

    if ((_g3d_light_type & (LT_SPEC | LT_DIFF)) != 0) {
        gr_set_fill_type(FILL_NORM);
        opcode_table[OP_JNORM] = &do_jnorm;
    }

    local_trace.status = g_itrp_err;
    local_trace.ops_executed = g_itrp_steps;
    local_trace.bad_opcode = g_itrp_bad_op;

    g_itrp_trace = NULL;
    g_itrp_base = NULL;
    g_itrp_len = 0;

    if (out_trace != NULL) {
        *out_trace = local_trace;
    }
    return local_trace.status;
}

// interpret the object
void interpreter_loop(uchar *object) {
    if (g_itrp_depth >= ITRP_MAX_DEPTH) {
        itrp_fail(-6, 0);
        return;
    }
    g_itrp_depth++;
    while (object != NULL && g_itrp_err == 0) {
        uint16_t op;
        uchar *(*handler)(uchar *);

        if (!itrp_need(object, 2)) {
            itrp_fail(-2, 0);
            break;
        }
        if (g_itrp_steps >= ITRP_MAX_STEPS) {
            itrp_fail(-7, model_read_u16((const uint8_t *)object));
            break;
        }
        op = model_read_u16((const uint8_t *)object);
        g_itrp_steps++;

        if (op >= n_ops || opcode_table[op] == NULL) {
            itrp_fail(-1, op);
            break;
        }
        handler = (uchar * (*)(uchar *)) opcode_table[op];
        object = handler(object);
    }
    g_itrp_depth--;
}

// opcodes.  [ebp] points at op on entry
uchar *do_debug(uchar *opcode) { return 0; }

uchar *do_eof(uchar *opcode) // and return extra level
{
    return 0;
}

// jnorm lbl,px,py,pz,nx,ny,nz
// v=viewer coords-p
// if (n*v)<0 then branch to lbl
uchar *do_jnorm(uchar *opcode) {
    g3s_vector pos;
    g3s_vector norm;
    if (!itrp_need(opcode, 28) || !itrp_read_vec3(opcode + 4, &pos) || !itrp_read_vec3(opcode + 16, &norm)) {
        return itrp_fail(-2, OP_JNORM);
    }
    if (g3_check_normal_facing(&norm, &pos))
        return opcode + 28; // surface is visible. continue
    else
        return itrp_branch_target(opcode, model_read_i16((const uint8_t *)(opcode + 2)), OP_JNORM);
}

// lnres pnt0,pnt1
uchar *do_lnres(uchar *opcode) {
    uint16_t p0_idx, p1_idx;
    g3s_point *p0, *p1;
    if (!itrp_need(opcode, 6))
        return NULL;
    p0_idx = model_read_u16((const uint8_t *)(opcode + 2));
    p1_idx = model_read_u16((const uint8_t *)(opcode + 4));
    p0 = itrp_res_get(p0_idx);
    p1 = itrp_res_get(p1_idx);
    if (p0 == NULL || p1 == NULL)
        return itrp_fail(-3, 2);
    g3_draw_line(p0, p1);
    return opcode + 6;
}

uchar *do_multires(uchar *opcode) {
    uint16_t count, first_idx, k;
    if (!itrp_need(opcode, 6))
        return NULL;
    count = model_read_u16((const uint8_t *)(opcode + 2));
    first_idx = model_read_u16((const uint8_t *)(opcode + 4));
    if ((uint32_t)first_idx + (uint32_t)count > N_RES_POINTS)
        return itrp_fail(-3, 3);
    if (!itrp_need(opcode, 6 + (size_t)count * 12))
        return itrp_fail(-2, 3);

    for (k = 0; k < count; k++) {
        g3s_vector v;
        if (!itrp_read_vec3(opcode + 6 + (size_t)k * 12, &v))
            return itrp_fail(-2, 3);
        resbuf[first_idx + k] = g3_transform_point(&v);
    }
    return opcode + 6 + (count * 12);
}

// this should do some cute matrix transform trick, not this ugly hack

// that kid from the wrong side came over my house again, decapitated all my
// dolls
//  and if you bore me, you lose your soul to me       - "Gepetto", Belly,
//  _Star_
uchar *do_scaleres(uchar *opcode) {
    // MLA - this routine appears to be buggy and can't possibly work, so I'm not
    // doing it yet.
    DEBUG("%s Call Mark!", __FUNCTION__);
    return itrp_fail(-1, 33);
}

// these put the address of an old point in the interpreter respnt array
// note they will get freed when the interpreter punts
uchar *do_vpnt_p(uchar *opcode) {
    uint16_t p_ofs, dst_idx;
    if (!itrp_need(opcode, 6))
        return NULL;
    p_ofs = model_read_u16((const uint8_t *)(opcode + 2));
    dst_idx = model_read_u16((const uint8_t *)(opcode + 4));
    if ((p_ofs >> 2) >= (PARM_DATA_SIZE / 4) || !itrp_res_slot(dst_idx))
        return itrp_fail(-3, 34);
    resbuf[dst_idx] = parm_handle_tab[p_ofs >> 2];
    return opcode + 6;
}

uchar *do_vpnt_v(uchar *opcode) {
    uint16_t v_idx, dst_idx;
    if (!itrp_need(opcode, 6))
        return NULL;
    v_idx = model_read_u16((const uint8_t *)(opcode + 2)) >> 2;
    dst_idx = model_read_u16((const uint8_t *)(opcode + 4));
    if (v_idx >= N_VPOINT_ENTRIES || !itrp_res_slot(dst_idx))
        return itrp_fail(-3, 35);
    resbuf[dst_idx] = _vpoint_tab[v_idx];
    return opcode + 6;
}

uchar *do_defres(uchar *opcode) {
    uint16_t dst_idx;
    g3s_vector v;
    if (!itrp_need(opcode, 16) || !itrp_read_vec3(opcode + 4, &v))
        return itrp_fail(-2, 21);
    dst_idx = model_read_u16((const uint8_t *)(opcode + 2));
    if (!itrp_res_slot(dst_idx))
        return itrp_fail(-3, 21);
    resbuf[dst_idx] = g3_transform_point(&v);
    return opcode + 16;
}

uchar *do_defres_i(uchar *opcode) {
    uint16_t dst_idx;
    g3s_vector v;
    g3s_phandle temphand;
    if (!itrp_need(opcode, 18) || !itrp_read_vec3(opcode + 4, &v))
        return itrp_fail(-2, 22);
    dst_idx = model_read_u16((const uint8_t *)(opcode + 2));
    if (!itrp_res_slot(dst_idx))
        return itrp_fail(-3, 22);

    temphand = g3_transform_point(&v);
    resbuf[dst_idx] = temphand;
    if (temphand != NULL) {
        temphand->i = model_read_i16((const uint8_t *)(opcode + 16));
        temphand->p3_flags |= PF_I;
    }

    return opcode + 18;
}

// polyres cnt,pnt0,pnt1,...
uchar *do_polyres(uchar *opcode) {
    uint16_t count, count2;
    const uchar *idx_ptr;

    if (!itrp_need(opcode, 4))
        return NULL;
    count2 = count = model_read_u16((const uint8_t *)(opcode + 2));
    if (count == 0 || count > 100)
        return itrp_fail(-3, 4);
    idx_ptr = opcode + 4;
    if (!itrp_need(idx_ptr, (size_t)count2 << 1))
        return itrp_fail(-2, 4);

    while (count > 0) {
        uint16_t p_idx;
        --count;
        p_idx = model_read_u16((const uint8_t *)(idx_ptr + ((size_t)count << 1)));
        poly_buf[count] = itrp_res_get(p_idx);
        if (poly_buf[count] == NULL)
            return itrp_fail(-3, 4);
    }

    opcode = (uchar *)(idx_ptr + ((size_t)count2 << 1));

    itrp_trace_poly((uint32_t)gr_get_fcolor(), count2, idx_ptr);

    gour_flag = _itrp_gour_flg;
    if ((_itrp_check_flg & 1) == 0)
        draw_poly_common(gr_get_fcolor(), count2, poly_buf);
    else
        check_and_draw_common(gr_get_fcolor(), count2, poly_buf);

    return opcode;
}

uchar *do_sortnorm(uchar *opcode) {
    g3s_vector pos;
    g3s_vector norm;
    uchar *t0;
    uchar *t1;
    if (!itrp_need(opcode, 30) || !itrp_read_vec3(opcode + 2, &pos) || !itrp_read_vec3(opcode + 14, &norm))
        return itrp_fail(-2, 6);

    t0 = itrp_branch_target(opcode, model_read_i16((const uint8_t *)(opcode + 26)), 6);
    if (t0 == NULL)
        return NULL;
    t1 = itrp_branch_target(opcode, model_read_i16((const uint8_t *)(opcode + 28)), 6);
    if (t1 == NULL)
        return NULL;

    if (g3_check_normal_facing(&norm, &pos)) {
        interpreter_loop(t0);
        if (g_itrp_err == 0)
            interpreter_loop(t1);
    } else {
        interpreter_loop(t1);
        if (g_itrp_err == 0)
            interpreter_loop(t0);
    }

    return (g_itrp_err == 0) ? (opcode + 30) : NULL;
}

uchar *do_goursurf(uchar *opcode) {
    if (!itrp_need(opcode, 4))
        return NULL;
    gouraud_base = ((fix)model_read_i16((const uint8_t *)(opcode + 2))) << 8;
    _itrp_gour_flg = 2;
    return opcode + 4;
}

uchar *do_gour_p(uchar *opcode) {
    uint16_t p_ofs;
    if (!itrp_need(opcode, 4))
        return NULL;
    p_ofs = model_read_u16((const uint8_t *)(opcode + 2));
    if (p_ofs >= PARM_DATA_SIZE)
        return itrp_fail(-3, 25);
    gouraud_base = ((fix)(unsigned char)parm_data[p_ofs]) << 8;
    _itrp_gour_flg = 2;
    return opcode + 4;
}

uchar *do_gour_vc(uchar *opcode) {
    uint16_t v_idx;
    if (!itrp_need(opcode, 4))
        return NULL;
    v_idx = model_read_u16((const uint8_t *)(opcode + 2));
    if (v_idx >= N_VCOLOR_ENTRIES)
        return itrp_fail(-3, 26);
    gouraud_base = ((long)_vcolor_tab[v_idx]) << 8;
    _itrp_gour_flg = 2;
    return opcode + 4;
}

uchar *do_draw_mode(uchar *opcode) {
    short flags;
    if (!itrp_need(opcode, 4))
        return NULL;

    flags = model_read_i16((const uint8_t *)(opcode + 2));
    _itrp_wire_flg = flags >> 8;
    flags &= 0x00ff;
    flags <<= 1;
    _itrp_check_flg = flags >> 8;
    flags &= 0x00ff;
    flags <<= 2;
    _itrp_gour_flg = flags - 1;
    return opcode + 4;
}

uchar *do_setshade(uchar *opcode) {
    uint16_t i;
    uchar *new_opcode;
    g3s_phandle temphand;

    if (!itrp_need(opcode, 4))
        return NULL;
    i = model_read_u16((const uint8_t *)(opcode + 2)); // get number of shades
    if (!itrp_need(opcode, 4 + ((size_t)i << 2)))
        return itrp_fail(-2, 8);
    new_opcode = opcode + 4 + ((size_t)i << 2);

    while (i > 0) {
        uint16_t p_idx;
        --i;
        p_idx = model_read_u16((const uint8_t *)(opcode + 4 + ((size_t)i << 2)));
        temphand = itrp_res_get(p_idx);
        if (temphand == NULL)
            return itrp_fail(-3, 8);
        temphand->i = model_read_i16((const uint8_t *)(opcode + 6 + ((size_t)i << 2)));
        temphand->p3_flags |= PF_I;
    }

    return new_opcode;
}

uchar *do_rgbshades(uchar *opcode) {
    uchar *new_opcode;
    uint16_t i;
    g3s_phandle temphand;

    if (!itrp_need(opcode, 4))
        return NULL;
    i = model_read_u16((const uint8_t *)(opcode + 2)); // get number of shades
    if (!itrp_need(opcode, 4 + (size_t)i * 10))
        return itrp_fail(-2, 29);
    new_opcode = opcode + 4;
    while (i > 0) {
        uint16_t p_idx;
        --i;
        p_idx = model_read_u16((const uint8_t *)new_opcode);
        temphand = itrp_res_get(p_idx);
        if (temphand == NULL)
            return itrp_fail(-3, 29);
        temphand->rgb = (grs_rgb)model_read_u32((const uint8_t *)(new_opcode + 2));
        temphand->p3_flags |= PF_RGB;
        new_opcode += 10;
    }
    return new_opcode;
}

uchar *do_setuv(uchar *opcode) {
    uint16_t p_idx;
    g3s_phandle temphand;

    if (!itrp_need(opcode, 12))
        return NULL;
    p_idx = model_read_u16((const uint8_t *)(opcode + 2));
    temphand = itrp_res_get(p_idx);
    if (temphand == NULL)
        return itrp_fail(-3, 36);
    temphand->uv.u = (sfix)(model_read_u32((const uint8_t *)(opcode + 4)) >> 8);
    temphand->uv.v = (sfix)(model_read_u32((const uint8_t *)(opcode + 8)) >> 8);
    temphand->p3_flags |= PF_U | PF_V;

    return opcode + 12;
}

uchar *do_uvlist(uchar *opcode) {
    uint16_t i;
    g3s_phandle temphand;

    if (!itrp_need(opcode, 4))
        return NULL;
    i = model_read_u16((const uint8_t *)(opcode + 2)); // get number of uvs
    if (!itrp_need(opcode, 4 + (size_t)i * 10))
        return itrp_fail(-2, 37);
    opcode += 4;
    while (i > 0) {
        uint16_t p_idx;
        --i;
        p_idx = model_read_u16((const uint8_t *)opcode);
        temphand = itrp_res_get(p_idx);
        if (temphand == NULL)
            return itrp_fail(-3, 37);
        temphand->uv.u = (sfix)(model_read_u32((const uint8_t *)(opcode + 2)) >> 8);
        temphand->uv.v = (sfix)(model_read_u32((const uint8_t *)(opcode + 6)) >> 8);
        temphand->p3_flags |= PF_U | PF_V;
        opcode += 10;
    }

    return opcode;
}

// should we be hacking _itrp_gour_flg?
uchar *do_setcolor(uchar *opcode) {
    if (!itrp_need(opcode, 4))
        return NULL;
    gr_set_fcolor(model_read_u16((const uint8_t *)(opcode + 2)));
    _itrp_gour_flg = 0;
    return opcode + 4;
}

uchar *do_getvcolor(uchar *opcode) {
    uint16_t v_idx;
    if (!itrp_need(opcode, 4))
        return NULL;
    v_idx = model_read_u16((const uint8_t *)(opcode + 2));
    if (v_idx >= N_VCOLOR_ENTRIES)
        return itrp_fail(-3, 27);
    gr_set_fcolor(_vcolor_tab[v_idx]);
    _itrp_gour_flg = 0;
    return opcode + 4;
}

uchar *do_getpcolor(uchar *opcode) {
    uint16_t p_ofs;
    if (!itrp_need(opcode, 4))
        return NULL;
    p_ofs = model_read_u16((const uint8_t *)(opcode + 2));
    if (p_ofs + 2 > PARM_DATA_SIZE)
        return itrp_fail(-3, 31);
    gr_set_fcolor(model_read_u16((const uint8_t *)(parm_data + p_ofs)));
    _itrp_gour_flg = 0;
    return opcode + 4;
}

uchar *do_getvscolor(uchar *opcode) {
    uint16_t v_idx;
    short temp;
    if (!itrp_need(opcode, 6))
        return NULL;
    v_idx = model_read_u16((const uint8_t *)(opcode + 2));
    if (v_idx >= N_VCOLOR_ENTRIES)
        return itrp_fail(-3, 28);

    temp = (byte)_vcolor_tab[v_idx];
    temp |= model_read_i16((const uint8_t *)(opcode + 4)) << 8;
    gr_set_fcolor(gr_get_light_tab()[temp]);
    return opcode + 6;
}

uchar *do_getpscolor(uchar *opcode) {
    uint16_t p_ofs;
    short temp;
    if (!itrp_need(opcode, 6))
        return NULL;
    p_ofs = model_read_u16((const uint8_t *)(opcode + 2));
    if (p_ofs >= PARM_DATA_SIZE)
        return itrp_fail(-3, 32);

    temp = (unsigned short)(unsigned char)parm_data[p_ofs];
    temp &= 0x00ff;
    temp |= model_read_i16((const uint8_t *)(opcode + 4)) << 8;
    gr_set_fcolor(gr_get_light_tab()[temp]);
    return opcode + 6;
}

uchar *do_x_rel(uchar *opcode) {
    uint16_t dst_idx, src_idx;
    g3s_point *src;
    if (!itrp_need(opcode, 10))
        return NULL;
    dst_idx = model_read_u16((const uint8_t *)(opcode + 2));
    src_idx = model_read_u16((const uint8_t *)(opcode + 4));
    src = itrp_res_get(src_idx);
    if (!itrp_res_slot(dst_idx) || src == NULL)
        return itrp_fail(-3, 10);
    resbuf[dst_idx] = g3_copy_add_delta_x(src, (fix)model_read_i32((const uint8_t *)(opcode + 6)));
    return opcode + 10;
}

uchar *do_y_rel(uchar *opcode) {
    uint16_t dst_idx, src_idx;
    g3s_point *src;
    if (!itrp_need(opcode, 10))
        return NULL;
    dst_idx = model_read_u16((const uint8_t *)(opcode + 2));
    src_idx = model_read_u16((const uint8_t *)(opcode + 4));
    src = itrp_res_get(src_idx);
    if (!itrp_res_slot(dst_idx) || src == NULL)
        return itrp_fail(-3, 11);
    resbuf[dst_idx] = g3_copy_add_delta_y(src, (fix)model_read_i32((const uint8_t *)(opcode + 6)));
    return opcode + 10;
}

uchar *do_z_rel(uchar *opcode) {
    uint16_t dst_idx, src_idx;
    g3s_point *src;
    if (!itrp_need(opcode, 10))
        return NULL;
    dst_idx = model_read_u16((const uint8_t *)(opcode + 2));
    src_idx = model_read_u16((const uint8_t *)(opcode + 4));
    src = itrp_res_get(src_idx);
    if (!itrp_res_slot(dst_idx) || src == NULL)
        return itrp_fail(-3, 12);
    resbuf[dst_idx] = g3_copy_add_delta_z(src, (fix)model_read_i32((const uint8_t *)(opcode + 6)));
    return opcode + 10;
}

uchar *do_xy_rel(uchar *opcode) {
    uint16_t dst_idx, src_idx;
    g3s_point *src;
    if (!itrp_need(opcode, 14))
        return NULL;
    dst_idx = model_read_u16((const uint8_t *)(opcode + 2));
    src_idx = model_read_u16((const uint8_t *)(opcode + 4));
    src = itrp_res_get(src_idx);
    if (!itrp_res_slot(dst_idx) || src == NULL)
        return itrp_fail(-3, 13);
    resbuf[dst_idx] = g3_copy_add_delta_xy(src, (fix)model_read_i32((const uint8_t *)(opcode + 6)),
                                           (fix)model_read_i32((const uint8_t *)(opcode + 10)));
    return opcode + 14;
}

uchar *do_xz_rel(uchar *opcode) {
    uint16_t dst_idx, src_idx;
    g3s_point *src;
    if (!itrp_need(opcode, 14))
        return NULL;
    dst_idx = model_read_u16((const uint8_t *)(opcode + 2));
    src_idx = model_read_u16((const uint8_t *)(opcode + 4));
    src = itrp_res_get(src_idx);
    if (!itrp_res_slot(dst_idx) || src == NULL)
        return itrp_fail(-3, 14);
    resbuf[dst_idx] = g3_copy_add_delta_xz(src, (fix)model_read_i32((const uint8_t *)(opcode + 6)),
                                           (fix)model_read_i32((const uint8_t *)(opcode + 10)));
    return opcode + 14;
}

uchar *do_yz_rel(uchar *opcode) {
    uint16_t dst_idx, src_idx;
    g3s_point *src;
    if (!itrp_need(opcode, 14))
        return NULL;
    dst_idx = model_read_u16((const uint8_t *)(opcode + 2));
    src_idx = model_read_u16((const uint8_t *)(opcode + 4));
    src = itrp_res_get(src_idx);
    if (!itrp_res_slot(dst_idx) || src == NULL)
        return itrp_fail(-3, 15);
    resbuf[dst_idx] = g3_copy_add_delta_yz(src, (fix)model_read_i32((const uint8_t *)(opcode + 6)),
                                           (fix)model_read_i32((const uint8_t *)(opcode + 10)));
    return opcode + 14;
}

static uchar *itrp_do_icall_axis(uchar *opcode, int axis_op) {
    uint16_t ang_ofs;
    int32_t rel_target;
    g3s_vector pos;
    fixang ang;
    uchar *sub_obj;

    if (!itrp_need(opcode, 20) || !itrp_read_vec3(opcode + 6, &pos))
        return itrp_fail(-2, (uint16_t)axis_op);

    ang_ofs = model_read_u16((const uint8_t *)(opcode + 18));
    if (ang_ofs + 2 > PARM_DATA_SIZE)
        return itrp_fail(-3, (uint16_t)axis_op);

    rel_target = model_read_i32((const uint8_t *)(opcode + 2));
    sub_obj = itrp_branch_target(opcode, rel_target, (uint16_t)axis_op);
    if (sub_obj == NULL)
        return NULL;

    ang = (fixang)model_read_u16((const uint8_t *)(parm_data + ang_ofs));
    if (axis_op == 16)
        g3_start_object_angles_x(&pos, ang);
    else if (axis_op == 18)
        g3_start_object_angles_y(&pos, ang);
    else
        g3_start_object_angles_z(&pos, ang);

    interpreter_loop(sub_obj);
    g3_end_object();

    return (g_itrp_err == 0) ? (opcode + 20) : NULL;
}

uchar *do_icall_p(uchar *opcode) { return itrp_do_icall_axis(opcode, 16); }

uchar *do_icall_h(uchar *opcode) { return itrp_do_icall_axis(opcode, 18); }

uchar *do_icall_b(uchar *opcode) { return itrp_do_icall_axis(opcode, 17); }

uchar *do_sfcal(uchar *opcode) {
    uchar *sub_obj;
    if (!itrp_need(opcode, 4))
        return NULL;
    sub_obj = itrp_branch_target(opcode, (int32_t)model_read_u16((const uint8_t *)(opcode + 2)), 20);
    if (sub_obj == NULL)
        return NULL;
    interpreter_loop(sub_obj);
    return (g_itrp_err == 0) ? (opcode + 4) : NULL;
}

// copy parms of stack. takes offset,count
uchar *do_getparms(uchar *opcode) {
    uint16_t dest_ofs, src_ofs, count, k;
    if (!itrp_need(opcode, 8))
        return NULL;
    dest_ofs = model_read_u16((const uint8_t *)(opcode + 2));
    src_ofs = model_read_u16((const uint8_t *)(opcode + 4));
    count = model_read_u16((const uint8_t *)(opcode + 6));
    if (dest_ofs + (uint32_t)count * 4 > PARM_DATA_SIZE ||
        src_ofs + (uint32_t)count * 4 > (uint32_t)sizeof(g_itrp_stack_parms) || (src_ofs & 3U) != 0)
        return itrp_fail(-3, 23);

    for (k = 0; k < count; k++) {
        uint32_t v = (uint32_t)g_itrp_stack_parms[(src_ofs >> 2) + k];
        memcpy(parm_data + dest_ofs + (k * 4), &v, 4);
    }

    return opcode + 8;
}

// copy parm block. ptr is on stack. takes dest_ofs,src_ptr_ofs,size
uchar *do_getparms_i(uchar *opcode) {
    uint16_t dest_ofs, src_ofs, count, k;
    g3s_point *dest;
    if (!itrp_need(opcode, 8))
        return NULL;
    dest_ofs = model_read_u16((const uint8_t *)(opcode + 2));
    src_ofs = model_read_u16((const uint8_t *)(opcode + 4));
    count = model_read_u16((const uint8_t *)(opcode + 6));
    if ((dest_ofs >> 2) >= (PARM_DATA_SIZE / 4) ||
        src_ofs + (uint32_t)count * 4 > (uint32_t)sizeof(g_itrp_stack_parms) || (src_ofs & 3U) != 0)
        return itrp_fail(-3, 24);
    dest = parm_handle_tab[dest_ofs >> 2];
    if (dest == NULL)
        return itrp_fail(-3, 24);
    for (k = 0; k < count && k < 3; k++) {
        dest->xyz[k] = (fix)g_itrp_stack_parms[(src_ofs >> 2) + k];
    }

    return opcode + 8;
}

uchar *do_dbg(uchar *opcode) {
    if (!itrp_need(opcode, 8))
        return NULL;
    return opcode + 8;
}

extern void (*g3_tmap_func)();
extern int temp_poly(long c, int n, grs_vertex **vpl);

uchar *do_tmap_op(uchar *opcode) {
    uint16_t vtext_idx, count, count2;
    const uchar *idx_ptr;

    if (!itrp_need(opcode, 6))
        return NULL;
    vtext_idx = model_read_u16((const uint8_t *)(opcode + 2));
    count2 = count = model_read_u16((const uint8_t *)(opcode + 4));
    if (vtext_idx >= N_VTEXT_ENTRIES || _vtext_tab[vtext_idx] == NULL || count == 0 || count > 100)
        return itrp_fail(-3, 38);
    idx_ptr = opcode + 6;
    if (!itrp_need(idx_ptr, (size_t)count2 * 2))
        return itrp_fail(-2, 38);

    while (count > 0) {
        uint16_t p_idx;
        --count;
        p_idx = model_read_u16((const uint8_t *)(idx_ptr + ((size_t)count << 1)));
        poly_buf[count] = itrp_res_get(p_idx);
        if (poly_buf[count] == NULL)
            return itrp_fail(-3, 38);
    }

    itrp_trace_poly(vtext_idx, count2, idx_ptr);

    ((int (*)(int, g3s_phandle *, grs_bitmap *)) * g3_tmap_func)(count2, poly_buf, _vtext_tab[vtext_idx]);

    return opcode + 6 + (count2 * 2);
}

// routines to shade objects
// mostly replacements for jnorm
// ljnorm lbl,px,py,pz,nx,ny,nz
// v=viewer coords-p
// if (n*v)<0 then branch to lbl
// does lit version of jnorm, for flat lighting
uchar *do_ljnorm(uchar *opcode) {
    g3s_vector pos;
    g3s_vector norm;
    if (!itrp_need(opcode, 28) || !itrp_read_vec3(opcode + 4, &pos) || !itrp_read_vec3(opcode + 16, &norm))
        return itrp_fail(-2, OP_JNORM);

    if (g3_check_normal_facing(&norm, &pos)) {
        g3s_point pt_norm;
        g3s_point pt_pos;
        memset(&pt_norm, 0, sizeof(pt_norm));
        memset(&pt_pos, 0, sizeof(pt_pos));
        pt_norm.vec = pos;
        pt_pos.vec = norm;
        g3_light_obj(&pt_norm, &pt_pos);
        return opcode + 28;
    } else
        return itrp_branch_target(opcode, model_read_i16((const uint8_t *)(opcode + 2)), OP_JNORM);
}

// light diff not near norm
uchar *do_ldjnorm(uchar *opcode) {
    fix temp;
    g3s_vector pos;
    g3s_vector norm;

    if (!itrp_need(opcode, 28) || !itrp_read_vec3(opcode + 4, &pos) || !itrp_read_vec3(opcode + 16, &norm))
        return itrp_fail(-2, OP_JNORM);

    if (g3_check_normal_facing(&norm, &pos)) {
        temp = g3_vec_dotprod(&_g3d_light_vec, &pos);
        temp <<= 1;
        if (temp < 0)
            temp = 0;
        temp += _g3d_amb_light;
        temp >>= 4;
        temp &= 0x0ffffff00;
        temp += _g3d_light_tab;
        gr_set_fill_parm(temp);

        return opcode + 28;
    } else
        return itrp_branch_target(opcode, model_read_i16((const uint8_t *)(opcode + 2)), OP_JNORM);
}

//external calls to these do-nothing functions can be safely removed
void FlipShort(short *sh) {}
void FlipLong(long *lng) {}
void FlipVector(short n, g3s_vector *vec) {}
