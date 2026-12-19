#ifndef SHOCKOLATE_PORT_MODEL_READ_H
#define SHOCKOLATE_PORT_MODEL_READ_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

static inline uint16_t model_read_u16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static inline int16_t model_read_i16(const uint8_t *p) {
    uint16_t u = model_read_u16(p);
    int16_t s = 0;
    memcpy(&s, &u, sizeof(s));
    return s;
}

static inline uint32_t model_read_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline int32_t model_read_i32(const uint8_t *p) {
    uint32_t u = model_read_u32(p);
    int32_t s = 0;
    memcpy(&s, &u, sizeof(s));
    return s;
}

static inline bool model_bytes_in_range(const uint8_t *base, size_t total_len,
                                        const uint8_t *ptr, size_t need_bytes) {
    if (base == NULL || ptr == NULL || ptr < base) {
        return false;
    }
    size_t off = (size_t)(ptr - base);
    if (off > total_len) {
        return false;
    }
    return need_bytes <= (total_len - off);
}

typedef struct PortModelTrace {
    int status;
    uint32_t ops_executed;
    uint32_t polys_drawn;
    uint32_t poly_order_hash;
    uint16_t bad_opcode;
    int32_t landmark_sx[4];
    int32_t landmark_sy[4];
    uint32_t landmark_count;
} PortModelTrace;

int g3_interpret_object_checked(const uint8_t *model_base, size_t model_bytes,
                                PortModelTrace *out_trace);

#ifdef SHOCKOLATE_PORT_MODEL_SELF_TEST
#include <stdio.h>
#include "3d.h"
#include "port/psp/canvas.h"

static inline void port_model_put_u16(uint8_t *dst, size_t *pos, uint16_t v) {
    dst[(*pos)++] = (uint8_t)(v & 0xffU);
    dst[(*pos)++] = (uint8_t)((v >> 8) & 0xffU);
}

static inline void port_model_put_i32(uint8_t *dst, size_t *pos, int32_t v) {
    uint32_t u = 0;
    memcpy(&u, &v, sizeof(u));
    dst[(*pos)++] = (uint8_t)(u & 0xffU);
    dst[(*pos)++] = (uint8_t)((u >> 8) & 0xffU);
    dst[(*pos)++] = (uint8_t)((u >> 16) & 0xffU);
    dst[(*pos)++] = (uint8_t)((u >> 24) & 0xffU);
}

static inline void port_model_put_vec3(uint8_t *dst, size_t *pos, int32_t x, int32_t y, int32_t z) {
    port_model_put_i32(dst, pos, x);
    port_model_put_i32(dst, pos, y);
    port_model_put_i32(dst, pos, z);
}

static inline size_t port_model_build_test_bytecode(uint8_t *buf, size_t cap) {
    size_t pos = 0;
    if (cap < 256) {
        return 0;
    }
    // Scale prefix (0)
    port_model_put_u16(buf, &pos, 0);

    // OP_MULTIRES (3): 4 vertices starting at slot 0
    port_model_put_u16(buf, &pos, 3);
    port_model_put_u16(buf, &pos, 4);
    port_model_put_u16(buf, &pos, 0);
    port_model_put_vec3(buf, &pos, -fix_make(1, 0), -fix_make(1, 0), 0);
    port_model_put_vec3(buf, &pos, fix_make(1, 0), -fix_make(1, 0), 0);
    port_model_put_vec3(buf, &pos, fix_make(1, 0), fix_make(1, 0), 0);
    port_model_put_vec3(buf, &pos, -fix_make(1, 0), fix_make(1, 0), 0);

    // OP_DEFRES (21): point 4 closer toward viewer (-Z)
    port_model_put_u16(buf, &pos, 21);
    port_model_put_u16(buf, &pos, 4);
    port_model_put_vec3(buf, &pos, 0, 0, -fix_make(1, 0));

    // OP_X_REL (10): point 5 = point 4 + (1.0, 0, 0)
    port_model_put_u16(buf, &pos, 10);
    port_model_put_u16(buf, &pos, 5);
    port_model_put_u16(buf, &pos, 4);
    port_model_put_i32(buf, &pos, fix_make(1, 0));

    // Back-facing OP_JNORM (1): skips culled polygon (28 bytes jnorm + 4 bytes setcolor + 10 bytes tri = +42)
    port_model_put_u16(buf, &pos, 1);
    port_model_put_u16(buf, &pos, (uint16_t)(28 + 4 + 10));
    port_model_put_vec3(buf, &pos, 0, 0, 0);
    port_model_put_vec3(buf, &pos, 0, 0, fix_make(1, 0));

    // Culled polygon (should be skipped!)
    port_model_put_u16(buf, &pos, 5);
    port_model_put_u16(buf, &pos, 0x99);
    port_model_put_u16(buf, &pos, 4);
    port_model_put_u16(buf, &pos, 3);
    port_model_put_u16(buf, &pos, 0);
    port_model_put_u16(buf, &pos, 1);
    port_model_put_u16(buf, &pos, 2);

    // Front-facing OP_JNORM (1): visible, falls through (+28)
    port_model_put_u16(buf, &pos, 1);
    port_model_put_u16(buf, &pos, 28);
    port_model_put_vec3(buf, &pos, 0, 0, 0);
    port_model_put_vec3(buf, &pos, 0, 0, -fix_make(1, 0));

    // OP_SETCOLOR (5) + OP_POLYRES (4): quad [0, 1, 2, 3]
    port_model_put_u16(buf, &pos, 5);
    port_model_put_u16(buf, &pos, 0x2A);
    port_model_put_u16(buf, &pos, 4);
    port_model_put_u16(buf, &pos, 4);
    port_model_put_u16(buf, &pos, 0);
    port_model_put_u16(buf, &pos, 1);
    port_model_put_u16(buf, &pos, 2);
    port_model_put_u16(buf, &pos, 3);

    // OP_SETCOLOR (5) + OP_POLYRES (4): triangle [0, 1, 4]
    port_model_put_u16(buf, &pos, 5);
    port_model_put_u16(buf, &pos, 0x5C);
    port_model_put_u16(buf, &pos, 4);
    port_model_put_u16(buf, &pos, 3);
    port_model_put_u16(buf, &pos, 0);
    port_model_put_u16(buf, &pos, 1);
    port_model_put_u16(buf, &pos, 4);

    // OP_LNRES (2): edge [4, 5]
    port_model_put_u16(buf, &pos, 2);
    port_model_put_u16(buf, &pos, 4);
    port_model_put_u16(buf, &pos, 5);

    // OP_EOF (0)
    port_model_put_u16(buf, &pos, 0);
    return pos;
}

static inline int port_model_exec_once(PortCanvas *cnv, const uint8_t *buf, size_t len,
                                       PortModelTrace *out_trace, uint32_t *out_crc) {
    port_canvas_clear(cnv, 0);
    g3_start_frame();

    g3s_vector view_pos;
    g3s_angvec view_ang;
    g3s_vector obj_pos;
    memset(&view_pos, 0, sizeof(view_pos));
    view_pos.gZ = -fix_make(4, 0);
    memset(&view_ang, 0, sizeof(view_ang));
    g3_set_view_angles(&view_pos, &view_ang, ORDER_XYZ, fix_make(1, 0));

    memset(&obj_pos, 0, sizeof(obj_pos));
    g3_start_object_angles_xyz(&obj_pos, 0x0600, 0x0900, 0x0300, ORDER_XYZ);
    int rc = g3_interpret_object_checked(buf, len, out_trace);
    g3_end_object();
    int lost = g3_end_frame();
    *out_crc = port_canvas_indexed_crc32(cnv);
    if (lost != 0) {
        return -100;
    }
    return rc;
}

static inline int port_model_run_self_test(char *out_buf, size_t out_cap) {
    static uint8_t s_pixels[320 * 200];
    PortCanvas cnv;
    if (port_canvas_init(&cnv, 320, 200, 320, s_pixels, sizeof(s_pixels)) != 0) {
        snprintf(out_buf, out_cap, "MODEL_ERR: canvas init failed\n");
        return -1;
    }
    if (g3_init(256, AXIS_RIGHT, AXIS_DOWN, AXIS_IN) <= 0) {
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "MODEL_ERR: g3_init failed\n");
        return -2;
    }

    uint8_t aligned_buf[320];
    uint8_t odd1_buf[328];
    uint8_t odd3_buf[328];
    memset(aligned_buf, 0, sizeof(aligned_buf));
    memset(odd1_buf, 0, sizeof(odd1_buf));
    memset(odd3_buf, 0, sizeof(odd3_buf));

    size_t model_len = port_model_build_test_bytecode(aligned_buf, sizeof(aligned_buf));
    if (model_len == 0) {
        g3_shutdown();
        port_canvas_shutdown(&cnv);
        return -3;
    }

    // Verify intentionally odd pointers (+1 and +3 mod 4) in separate buffers
    uint8_t *odd1 = odd1_buf + (1U - ((uintptr_t)odd1_buf & 1U));
    uint8_t *odd3 = odd3_buf + ((3U - ((uintptr_t)odd3_buf & 3U)) & 3U);
    memcpy(odd1, aligned_buf, model_len);
    memcpy(odd3, aligned_buf, model_len);

    PortModelTrace t_aligned, t_odd1, t_odd3;
    uint32_t crc_aligned = 0, crc_odd1 = 0, crc_odd3 = 0;

    int rc0 = port_model_exec_once(&cnv, aligned_buf, model_len, &t_aligned, &crc_aligned);
    int rc1 = port_model_exec_once(&cnv, odd1, model_len, &t_odd1, &crc_odd1);
    int rc3 = port_model_exec_once(&cnv, odd3, model_len, &t_odd3, &crc_odd3);

    // Malformed model 1: bad opcode 0x00ff
    uint8_t bad_op_buf[16];
    size_t bad_len = 0;
    port_model_put_u16(bad_op_buf, &bad_len, 0);
    port_model_put_u16(bad_op_buf, &bad_len, 0x00ffU);
    port_model_put_u16(bad_op_buf, &bad_len, 0);
    PortModelTrace t_bad;
    uint32_t crc_bad = 0;
    int rc_bad = port_model_exec_once(&cnv, bad_op_buf, bad_len, &t_bad, &crc_bad);

    // Malformed model 2: NULL slot opcode 19 (0x0013)
    uint8_t null_op_buf[16];
    size_t null_len = 0;
    port_model_put_u16(null_op_buf, &null_len, 0);
    port_model_put_u16(null_op_buf, &null_len, 19U);
    port_model_put_u16(null_op_buf, &null_len, 0);
    PortModelTrace t_null;
    uint32_t crc_null = 0;
    int rc_null = port_model_exec_once(&cnv, null_op_buf, null_len, &t_null, &crc_null);

    // Malformed model 3: out-of-bounds OP_JNORM relative target
    uint8_t oob_buf[40];
    size_t oob_len = 0;
    port_model_put_u16(oob_buf, &oob_len, 0);
    port_model_put_u16(oob_buf, &oob_len, 1U);
    port_model_put_u16(oob_buf, &oob_len, 512U);
    port_model_put_vec3(oob_buf, &oob_len, 0, 0, 0);
    port_model_put_vec3(oob_buf, &oob_len, 0, 0, fix_make(1, 0));
    PortModelTrace t_oob;
    uint32_t crc_oob = 0;
    int rc_oob = port_model_exec_once(&cnv, oob_buf, oob_len, &t_oob, &crc_oob);

    g3_shutdown();
    port_canvas_shutdown(&cnv);

    bool landmarks_ok = (t_aligned.landmark_count == 4U && t_odd1.landmark_count == 4U &&
                         t_odd3.landmark_count == 4U);
    for (int k = 0; k < 4 && landmarks_ok; k++) {
        if (t_aligned.landmark_sx[k] != t_odd1.landmark_sx[k] ||
            t_aligned.landmark_sy[k] != t_odd1.landmark_sy[k] ||
            t_aligned.landmark_sx[k] != t_odd3.landmark_sx[k] ||
            t_aligned.landmark_sy[k] != t_odd3.landmark_sy[k]) {
            landmarks_ok = false;
        }
    }

    if (rc0 != 0 || rc1 != 0 || rc3 != 0 || t_aligned.polys_drawn != 2U ||
        t_aligned.poly_order_hash != t_odd1.poly_order_hash ||
        t_aligned.poly_order_hash != t_odd3.poly_order_hash ||
        !landmarks_ok || crc_aligned == 0U || crc_aligned != crc_odd1 || crc_aligned != crc_odd3 ||
        rc_bad >= 0 || t_bad.bad_opcode != 0x00ffU ||
        rc_null >= 0 || t_null.bad_opcode != 19U ||
        rc_oob >= 0) {
        snprintf(out_buf, out_cap,
                 "MODEL_ERR: rc=(%d,%d,%d) polys=(%u,%u,%u) crc=(0x%08x,0x%08x,0x%08x) "
                 "rej=(%d/%u,%d/%u,%d)\n",
                 rc0, rc1, rc3, (unsigned)t_aligned.polys_drawn, (unsigned)t_odd1.polys_drawn,
                 (unsigned)t_odd3.polys_drawn, (unsigned)crc_aligned, (unsigned)crc_odd1,
                 (unsigned)crc_odd3, rc_bad, (unsigned)t_bad.bad_opcode, rc_null,
                 (unsigned)t_null.bad_opcode, rc_oob);
        return -4;
    }

    int written = snprintf(out_buf, out_cap,
                           "MODEL_ALIGN: status=%d ops=%u polys=%u order=0x%08x crc=0x%08x\n"
                           "MODEL_ODD: p1_crc=0x%08x p3_crc=0x%08x "
                           "lm0=(%d,%d) lm1=(%d,%d) lm2=(%d,%d) lm3=(%d,%d)\n"
                           "MODEL_REJECT: bad=%d(op=0x%x) null=%d(op=0x%x) oob=%d\n",
                           t_aligned.status, (unsigned)t_aligned.ops_executed,
                           (unsigned)t_aligned.polys_drawn, (unsigned)t_aligned.poly_order_hash,
                           (unsigned)crc_aligned, (unsigned)crc_odd1, (unsigned)crc_odd3,
                           (int)t_aligned.landmark_sx[0], (int)t_aligned.landmark_sy[0],
                           (int)t_aligned.landmark_sx[1], (int)t_aligned.landmark_sy[1],
                           (int)t_aligned.landmark_sx[2], (int)t_aligned.landmark_sy[2],
                           (int)t_aligned.landmark_sx[3], (int)t_aligned.landmark_sy[3],
                           rc_bad, (unsigned)t_bad.bad_opcode, rc_null,
                           (unsigned)t_null.bad_opcode, rc_oob);
    if (written < 0 || (size_t)written >= out_cap) {
        return -5;
    }
    return 0;
}
#endif // SHOCKOLATE_PORT_MODEL_SELF_TEST

#ifdef __cplusplus
}
#endif

#endif // SHOCKOLATE_PORT_MODEL_READ_H
