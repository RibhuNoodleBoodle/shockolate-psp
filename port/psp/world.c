#include "port/world.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "lg_types.h"
#include "lg.h"
#include "error.h"
#include "rect.h"
#include "2d.h"
#include "3d.h"
#include "res.h"
#include "archiveformat.h"
#include "edms.h"
#include "fix.h"
#include "frcamera.h"
#include "frtypes.h"
#include "frflags.h"
#include "frintern.h"
#include "frprotox.h"
#include "gamewrap.h"
#include "map.h"
#include "objects.h"
#include "refstuf.h"
#include "player.h"
#include "port/psp/canvas.h"
#include "port/psp/ge.h"
#include "port/psp/scene.h"
#include "region.h"
#include "textmaps.h"
#include "tilename.h"

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-function-type"
#endif

// Player layout definitions from Shockolate GameSrc (32-byte DOS / 64-byte Enhanced puzzles)
#define PL_MFD_PUZZLE_SIZE 32
#include "playerlayout.h"
#undef PL_MFD_PUZZLE_SIZE
#define PL_MFD_PUZZLE_SIZE 64
#include "playerlayout.h"
#undef PL_MFD_PUZZLE_SIZE

// World tables owned cleanly by scene.c + texture list for level loading
extern int _game_fr_tmap;
short loved_textures[NUM_LOADED_TEXTURES];

#define WORLD_LZW_MAX_CODES 16384u
#define WORLD_LZW_FLUSH_CODE 16382u
#define WORLD_LZW_END_CODE 16383u
#define WORLD_LZW_STACK_LEN 4096u
// 16384*2 (prefix u16) + 16384 (append u8) + 4096 (decode stack) = 53248 bytes
#define WORLD_LZW_WORK_BYTES (WORLD_LZW_MAX_CODES * 2u + WORLD_LZW_MAX_CODES + WORLD_LZW_STACK_LEN)

// -----------------------------------------------------------------------------
// CRC32 + Alignment-safe bounded ResDecode implementation
// -----------------------------------------------------------------------------
static uint32_t world_crc32_bytes(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = (uint32_t)(-(int32_t)(crc & 1u));
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

static uint16_t world_u16_le(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t world_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int world_res_decode_into(const uint8_t *raw, size_t raw_len, const ResLayout *layout,
                                 void *dst_buf, size_t dst_cap, size_t *out_bytes) {
    if (raw == NULL || layout == NULL || dst_buf == NULL || layout->dsize == 0 || layout->msize == 0) {
        return PORT_WORLD_ERR_INVALID;
    }

    size_t nentries = 1;
    if (layout->flags & LAYOUT_FLAG_ARRAY) {
        if ((raw_len % layout->dsize) != 0 || raw_len == 0) {
            return PORT_WORLD_ERR_TRUNCATED;
        }
        nentries = raw_len / layout->dsize;
    } else {
        if (raw_len < layout->dsize) {
            return PORT_WORLD_ERR_TRUNCATED;
        }
    }

    if (nentries > dst_cap / layout->msize) {
        return PORT_WORLD_ERR_BAD_FORMAT;
    }
    size_t need_mem = nentries * layout->msize;
    if (layout->flags & LAYOUT_FLAG_RAW_DATA_FOLLOWS) {
        size_t extra = raw_len - layout->dsize;
        if (need_mem + extra > dst_cap) {
            return PORT_WORLD_ERR_BAD_FORMAT;
        }
        need_mem += extra;
    }

    memset(dst_buf, 0, need_mem);

    const uint8_t *rp = raw;
    const uint8_t *raw_end = raw + raw_len;
    for (size_t i = 0; i < nentries; i++) {
        uint8_t *b = ((uint8_t *)dst_buf) + i * layout->msize;
        const ResField *field = layout->fields;
        while (field->type != RFFT_END) {
            uint8_t *bp = b + field->offset;
            if (field->type > RFFT_BIN_BASE) {
                size_t binsize = (size_t)(field->type - RFFT_BIN_BASE);
                if ((size_t)(raw_end - rp) < binsize) {
                    return PORT_WORLD_ERR_TRUNCATED;
                }
                memcpy(bp, rp, binsize);
                rp += binsize;
            } else {
                switch (field->type) {
                case RFFT_PAD:
                    if ((field + 1)->type != RFFT_END && (size_t)(raw_end - rp) < field->offset) {
                        return PORT_WORLD_ERR_TRUNCATED;
                    }
                    rp += field->offset;
                    break;
                case RFFT_UINT8:
                    if ((size_t)(raw_end - rp) < 1u) {
                        return PORT_WORLD_ERR_TRUNCATED;
                    }
                    *bp = *rp++;
                    break;
                case RFFT_UINT16: {
                    if ((size_t)(raw_end - rp) < 2u) {
                        return PORT_WORLD_ERR_TRUNCATED;
                    }
                    uint16_t v = world_u16_le(rp);
                    memcpy(bp, &v, sizeof(v));
                    rp += 2;
                    break;
                }
                case RFFT_UINT32: {
                    if ((size_t)(raw_end - rp) < 4u) {
                        return PORT_WORLD_ERR_TRUNCATED;
                    }
                    uint32_t v = world_u32_le(rp);
                    memcpy(bp, &v, sizeof(v));
                    rp += 4;
                    break;
                }
                case RFFT_INTPTR: {
                    if ((size_t)(raw_end - rp) < 4u) {
                        return PORT_WORLD_ERR_TRUNCATED;
                    }
                    uintptr_t v = (uintptr_t)world_u32_le(rp);
                    memcpy(bp, &v, sizeof(v));
                    rp += 4;
                    break;
                }
                case RFFT_RAW: {
                    size_t rem = (size_t)(raw_end - rp);
                    memcpy(bp, rp, rem);
                    rp = raw_end;
                    break;
                }
                default:
                    return PORT_WORLD_ERR_BAD_FORMAT;
                }
            }
            field++;
        }
    }

    if (out_bytes != NULL) {
        *out_bytes = need_mem;
    }
    return PORT_WORLD_OK;
}

// Symbols referenced by archiveformat.c's ResourceFormat tables when linked into shockolate_psp_fr
void *ResDecode(void *raw, size_t *size, UserDecodeData ud) {
    if (raw == NULL || size == NULL || ud == 0) {
        return NULL;
    }
    const ResLayout *layout = (const ResLayout *)ud;
    size_t nentries = (layout->flags & LAYOUT_FLAG_ARRAY) ? (*size / layout->dsize) : 1u;
    size_t bufsize = layout->msize * nentries;
    if (layout->flags & LAYOUT_FLAG_RAW_DATA_FOLLOWS) {
        if (*size < layout->dsize) {
            return NULL;
        }
        bufsize += *size - layout->dsize;
    }
    void *buff = malloc(bufsize);
    if (buff == NULL) {
        return NULL;
    }
    size_t actual = 0;
    if (world_res_decode_into((const uint8_t *)raw, *size, layout, buff, bufsize, &actual) != PORT_WORLD_OK) {
        free(buff);
        return NULL;
    }
    *size = actual;
    return buff;
}

void *ResEncode(void *cooked, size_t *size, UserDecodeData ud) {
    (void)cooked;
    (void)size;
    (void)ud;
    return NULL;
}

// -----------------------------------------------------------------------------
// Bounded 14-bit LZW expander (matches RES/Source/lzw.c bit order, checks bounds & cycles)
// -----------------------------------------------------------------------------
int port_world_lzw_expand_safe(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap,
                               uint8_t *lzw_work, size_t *out_written) {
    if (src == NULL || dst == NULL || lzw_work == NULL || src_len == 0 || dst_cap == 0) {
        return PORT_WORLD_ERR_INVALID;
    }

    uint16_t *prefix = (uint16_t *)lzw_work;
    uint8_t *append = lzw_work + WORLD_LZW_MAX_CODES * sizeof(uint16_t);
    uint8_t *stack = append + WORLD_LZW_MAX_CODES;

    size_t src_pos = 0;
    size_t out_pos = 0;
    int32_t bit_count = 0;
    uint32_t bit_buf = 0;

    uint32_t next_code = 256u;
    uint32_t old_code = 0;
    uint32_t character = 0;

    #define READ_CODE_14(dst_var)                                                     \
        do {                                                                          \
            while (bit_count <= 24 && src_pos < src_len) {                            \
                bit_buf |= ((uint32_t)src[src_pos++]) << (uint32_t)(24 - bit_count);  \
                bit_count += 8;                                                       \
            }                                                                         \
            if (bit_count < 14) {                                                     \
                return PORT_WORLD_ERR_TRUNCATED;                                      \
            }                                                                         \
            (dst_var) = bit_buf >> (32u - 14u);                                       \
            bit_buf <<= 14u;                                                          \
            bit_count -= 14;                                                          \
        } while (0)

    READ_CODE_14(old_code);
    if (old_code == WORLD_LZW_END_CODE) {
        if (out_written != NULL) {
            *out_written = 0;
        }
        return PORT_WORLD_OK;
    }
    if (old_code >= 256u) {
        return PORT_WORLD_ERR_CORRUPT;
    }
    character = old_code;
    dst[out_pos++] = (uint8_t)old_code;

    while (out_pos < dst_cap) {
        uint32_t new_code = 0;
        READ_CODE_14(new_code);
        if (new_code == WORLD_LZW_END_CODE) {
            break;
        }
        if (new_code == WORLD_LZW_FLUSH_CODE) {
            next_code = 256u;
            READ_CODE_14(old_code);
            if (old_code == WORLD_LZW_END_CODE) {
                break;
            }
            if (old_code >= 256u) {
                return PORT_WORLD_ERR_CORRUPT;
            }
            character = old_code;
            if (out_pos >= dst_cap) {
                break;
            }
            dst[out_pos++] = (uint8_t)old_code;
            continue;
        }

        if (new_code > next_code || new_code >= WORLD_LZW_FLUSH_CODE) {
            return PORT_WORLD_ERR_CORRUPT;
        }

        size_t sp = 0;
        uint32_t code = new_code;
        if (code == next_code) {
            stack[sp++] = (uint8_t)character;
            code = old_code;
        }
        while (code > 255u) {
            if (code >= next_code || sp >= WORLD_LZW_STACK_LEN - 1u) {
                return PORT_WORLD_ERR_CORRUPT;
            }
            stack[sp++] = append[code];
            code = prefix[code];
        }
        stack[sp++] = (uint8_t)code;
        character = (uint32_t)code;

        while (sp > 0) {
            sp--;
            if (out_pos >= dst_cap) {
                // Exact dst_cap hit while trailing data or END code follows is bounded completion
                if (out_written != NULL) {
                    *out_written = out_pos;
                }
                return PORT_WORLD_OK;
            }
            dst[out_pos++] = stack[sp];
        }

        if (next_code <= WORLD_LZW_FLUSH_CODE - 1u) {
            prefix[next_code] = (uint16_t)old_code;
            append[next_code] = (uint8_t)character;
            next_code++;
        }
        old_code = new_code;
    }

    #undef READ_CODE_14

    if (out_written != NULL) {
        *out_written = out_pos;
    }
    return PORT_WORLD_OK;
}

// -----------------------------------------------------------------------------
// Bounded resource extraction from PortResArchive
// -----------------------------------------------------------------------------
static int world_extract_entry(PortWorld *world, uint16_t res_id, uint8_t **out_raw, size_t *out_len) {
    if (world == NULL || !world->open || out_raw == NULL || out_len == NULL) {
        return PORT_WORLD_ERR_INVALID;
    }
    *out_raw = NULL;
    *out_len = 0;

    const PortResEntryMeta *meta = port_res_archive_find(&world->archive, res_id);
    if (meta == NULL) {
        return PORT_WORLD_ERR_BAD_FORMAT;
    }
    if (meta->size == 0 || meta->size > (512u * 1024u) || meta->csize == 0 || meta->csize > (512u * 1024u)) {
        return PORT_WORLD_ERR_BAD_FORMAT;
    }

    uint8_t *comp = (uint8_t *)malloc(meta->csize);
    if (comp == NULL) {
        return PORT_WORLD_ERR_OOM;
    }
    size_t got_raw = 0;
    if ((meta->flags & RDF_LZW) != 0u) {
        if (port_file_seek(&world->archive.file, (int64_t)meta->file_offset, SEEK_SET) != PORT_PATH_OK ||
            port_file_read(&world->archive.file, comp, meta->csize, &got_raw) != PORT_PATH_OK ||
            got_raw != meta->csize) {
            free(comp);
            return PORT_WORLD_ERR_IO;
        }
    } else {
        if (port_res_archive_read_raw(&world->archive, res_id, comp, meta->csize, &got_raw) != PORT_RES_OK ||
            got_raw != meta->csize) {
            free(comp);
            return PORT_WORLD_ERR_IO;
        }
    }

    if (meta->flags & RDF_LZW) {
        uint8_t *exp = (uint8_t *)malloc(meta->size);
        if (exp == NULL) {
            free(comp);
            return PORT_WORLD_ERR_OOM;
        }
        size_t got_len = 0;
        int lrc = port_world_lzw_expand_safe(comp, meta->csize, exp, meta->size, world->lzw_work, &got_len);
        free(comp);
        if (lrc != PORT_WORLD_OK || got_len != meta->size) {
            free(exp);
            return (lrc != PORT_WORLD_OK) ? lrc : PORT_WORLD_ERR_TRUNCATED;
        }
        *out_raw = exp;
        *out_len = got_len;
        return PORT_WORLD_OK;
    }

    *out_raw = comp;
    *out_len = meta->csize;
    return PORT_WORLD_OK;
}

// -----------------------------------------------------------------------------
// World open/close/load/dispose/validate
// -----------------------------------------------------------------------------
int port_world_open(PortWorld *world, const PortPaths *paths, const char *archive_rel_path) {
    if (world == NULL || paths == NULL || archive_rel_path == NULL) {
        return PORT_WORLD_ERR_INVALID;
    }
    memset(world, 0, sizeof(*world));

    world->lzw_work = (uint8_t *)malloc(WORLD_LZW_WORK_BYTES);
    if (world->lzw_work == NULL) {
        return PORT_WORLD_ERR_OOM;
    }
    if (port_res_archive_open(paths, archive_rel_path, &world->archive) != PORT_RES_OK) {
        free(world->lzw_work);
        world->lzw_work = NULL;
        return PORT_WORLD_ERR_IO;
    }
    world->open = true;
    world->loaded_level = -1;
    return PORT_WORLD_OK;
}

void port_world_dispose_level(PortWorld *world) {
    if (global_map != NULL) {
        memset(global_map, 0, MAP_ROWS * MAP_COLS * sizeof(MapElem));
    }
    if (global_fullmap != NULL) {
        memset(global_fullmap, 0, sizeof(FullMap));
        global_fullmap->map = global_map;
    }
    memset(objs, 0, sizeof(objs));
    memset(objRefs, 0, sizeof(objRefs));
    memset(objsDealt, 0, sizeof(objsDealt));
    memset(refdealt, 0, sizeof(refdealt));
    memset(loved_textures, 0, sizeof(loved_textures));

    if (world != NULL) {
        world->level_loaded = false;
        world->loaded_level = -1;
        memset(&world->summary, 0, sizeof(world->summary));
    }
}

void port_world_close(PortWorld *world) {
    if (world == NULL) {
        return;
    }
    port_world_dispose_level(world);
    if (world->open) {
        port_res_archive_close(&world->archive);
        world->open = false;
    }
    free(world->lzw_work);
    world->lzw_work = NULL;
}

int port_world_load_level(PortWorld *world, int level_num) {
    if (world == NULL || !world->open || level_num < 0 || level_num > 15) {
        return PORT_WORLD_ERR_INVALID;
    }
    port_world_dispose_level(world);

    uint16_t base_id = (uint16_t)ResIdFromLevel(level_num);
    uint8_t *raw = NULL;
    size_t raw_len = 0;
    size_t dec_bytes = 0;
    int err = PORT_WORLD_OK;

    // 1. map_version (idx + 0)
    err = world_extract_entry(world, base_id, &raw, &raw_len);
    if (err != PORT_WORLD_OK) {
        port_world_dispose_level(world);
        return err;
    }
    uint32_t map_version = 0;
    err = world_res_decode_into(raw, raw_len, (const ResLayout *)LevelVersion11Format[0].data,
                                &map_version, sizeof(map_version), &dec_bytes);
    free(raw);
    if (err != PORT_WORLD_OK || (map_version != 11u && map_version != 12u)) {
        port_world_dispose_level(world);
        return PORT_WORLD_ERR_VALIDATION;
    }

    const ResourceFormat *table = (map_version > MAP_VERSION_NUMBER) ? LevelVersion12Format : LevelVersion11Format;

    // 2. object_version (idx + 1)
    err = world_extract_entry(world, (uint16_t)(base_id + 1u), &raw, &raw_len);
    if (err != PORT_WORLD_OK) {
        port_world_dispose_level(world);
        return err;
    }
    uint32_t obj_version = 0;
    err = world_res_decode_into(raw, raw_len, (const ResLayout *)table[1].data,
                                &obj_version, sizeof(obj_version), &dec_bytes);
    free(raw);
    if (err != PORT_WORLD_OK || obj_version < 17u || obj_version > 64u) {
        port_world_dispose_level(world);
        return PORT_WORLD_ERR_VALIDATION;
    }

    // 3. FullMap (idx + 2)
    err = world_extract_entry(world, (uint16_t)(base_id + 2u), &raw, &raw_len);
    if (err != PORT_WORLD_OK) {
        port_world_dispose_level(world);
        return err;
    }
    err = world_res_decode_into(raw, raw_len, (const ResLayout *)table[2].data,
                                global_fullmap, sizeof(FullMap), &dec_bytes);
    free(raw);
    global_fullmap->map = global_map;
    if (err != PORT_WORLD_OK || global_fullmap->x_size != MAP_COLS || global_fullmap->y_size != MAP_ROWS ||
        global_fullmap->x_shft != DEFAULT_XSHF || global_fullmap->y_shft != DEFAULT_YSHF ||
        global_fullmap->z_shft < 1 || global_fullmap->z_shft > 5) {
        port_world_dispose_level(world);
        return -71;
    }

    // 4. MapElem[64*64] (idx + 3)
    err = world_extract_entry(world, (uint16_t)(base_id + 3u), &raw, &raw_len);
    if (err != PORT_WORLD_OK) {
        port_world_dispose_level(world);
        return err;
    }
    err = world_res_decode_into(raw, raw_len, (const ResLayout *)table[3].data,
                                global_map, MAP_ROWS * MAP_COLS * sizeof(MapElem), &dec_bytes);
    free(raw);
    if (err != PORT_WORLD_OK || dec_bytes != MAP_ROWS * MAP_COLS * sizeof(MapElem)) {
        port_world_dispose_level(world);
        return -72;
    }

    // 5. loved_textures[54] (idx + 5)
    err = world_extract_entry(world, (uint16_t)(base_id + 5u), &raw, &raw_len);
    if (err != PORT_WORLD_OK) {
        port_world_dispose_level(world);
        return err;
    }
    err = world_res_decode_into(raw, raw_len, (const ResLayout *)table[5].data,
                                loved_textures, sizeof(loved_textures), &dec_bytes);
    free(raw);
    if (err != PORT_WORLD_OK) {
        port_world_dispose_level(world);
        return -73;
    }

    // 6. objs[NUM_OBJECTS] (idx + 6) using version-matched ObjV11Layout / ObjV12Layout
    err = world_extract_entry(world, (uint16_t)(base_id + 6u), &raw, &raw_len);
    if (err != PORT_WORLD_OK) {
        port_world_dispose_level(world);
        return err;
    }
    err = world_res_decode_into(raw, raw_len, (const ResLayout *)table[6].data,
                                objs, sizeof(objs), &dec_bytes);
    free(raw);
    if (err != PORT_WORLD_OK) {
        port_world_dispose_level(world);
        return PORT_WORLD_ERR_CORRUPT;
    }

    // 7. objRefs[NUM_REF_OBJECTS] (idx + 7)
    err = world_extract_entry(world, (uint16_t)(base_id + 7u), &raw, &raw_len);
    if (err != PORT_WORLD_OK) {
        port_world_dispose_level(world);
        return err;
    }
    err = world_res_decode_into(raw, raw_len, (const ResLayout *)table[7].data,
                                objRefs, sizeof(objRefs), &dec_bytes);
    free(raw);
    if (err != PORT_WORLD_OK) {
        port_world_dispose_level(world);
        return PORT_WORLD_ERR_CORRUPT;
    }

    // Validate tile objRefs, active objects, and objRef chains strictly before declaring ready
    uint32_t open_tiles = 0;
    uint32_t solid_tiles = 0;
    int16_t best_x = -1;
    int16_t best_y = -1;

    for (int y = 0; y < MAP_ROWS; y++) {
        for (int x = 0; x < MAP_COLS; x++) {
            MapElem *me = MAP_GET_XY(x, y);
            if (me->objRef < 0 || me->objRef >= NUM_REF_OBJECTS) {
                port_world_dispose_level(world);
                return -74;
            }
            if (me_tiletype(me) == TILE_SOLID) {
                solid_tiles++;
            } else {
                open_tiles++;
                if (me_tiletype(me) == TILE_OPEN && x >= 12 && x <= 52 && y >= 12 && y <= 52) {
                    // Pick a reproducible open room cell near center
                    if (best_x < 0 ||
                        (abs(x - 32) + abs(y - 32)) < (abs(best_x - 32) + abs(best_y - 32))) {
                        best_x = (int16_t)x;
                        best_y = (int16_t)y;
                    }
                }
            }
        }
    }

    if (open_tiles == 0 || best_x < 0) {
        port_world_dispose_level(world);
        return -75;
    }

    uint32_t active_objs = 0;
    for (int i = 0; i < NUM_OBJECTS; i++) {
        if (objs[i].active) {
            if (objs[i].obclass >= NUM_CLASSES || objs[i].ref < 0 || objs[i].ref >= NUM_REF_OBJECTS) {
                port_world_dispose_level(world);
                return -76;
            }
            active_objs++;
        }
    }

    uint32_t active_refs = 0;
    for (int r = 0; r < NUM_REF_OBJECTS; r++) {
        if (objRefs[r].obj != OBJ_NULL) {
            if (objRefs[r].obj < 0 || objRefs[r].obj >= NUM_OBJECTS ||
                objRefs[r].next < 0 || objRefs[r].next >= NUM_REF_OBJECTS ||
                objRefs[r].nextref < 0 || objRefs[r].nextref >= NUM_REF_OBJECTS) {
                port_world_dispose_level(world);
                return -77;
            }
            active_refs++;
        }
    }

    world->summary.level_num = level_num;
    world->summary.map_version = map_version;
    world->summary.object_version = obj_version;
    world->summary.x_size = (uint32_t)global_fullmap->x_size;
    world->summary.y_size = (uint32_t)global_fullmap->y_size;
    world->summary.x_shft = (uint32_t)global_fullmap->x_shft;
    world->summary.y_shft = (uint32_t)global_fullmap->y_shft;
    world->summary.z_shft = (uint32_t)global_fullmap->z_shft;
    world->summary.cyber = global_fullmap->cyber;
    world->summary.active_objects = active_objs;
    world->summary.active_objrefs = active_refs;
    world->summary.open_tiles = open_tiles;
    world->summary.solid_tiles = solid_tiles;
    world->summary.map_crc32 = world_crc32_bytes((const uint8_t *)global_map,
                                                 MAP_ROWS * MAP_COLS * sizeof(MapElem));
    world->summary.objs_crc32 = world_crc32_bytes((const uint8_t *)objs, sizeof(objs));
    world->summary.cam_tile_x = best_x;
    world->summary.cam_tile_y = best_y;
    world->summary.loved_tex_0 = (uint16_t)loved_textures[0];
    world->summary.loved_tex_1 = (uint16_t)loved_textures[1];

    world->level_loaded = true;
    world->loaded_level = level_num;
    return PORT_WORLD_OK;
}

int port_world_decode_player_from_file(const PortPaths *paths, const char *save_rel_path,
                                       uint16_t res_id, int *out_layout_kind,
                                       uint8_t *out_level, uint16_t *out_rep) {
    if (paths == NULL || save_rel_path == NULL) {
        return PORT_WORLD_ERR_INVALID;
    }
    PortWorld tmp;
    int rc = port_world_open(&tmp, paths, save_rel_path);
    if (rc != PORT_WORLD_OK) {
        return rc;
    }
    uint8_t *raw = NULL;
    size_t raw_len = 0;
    rc = world_extract_entry(&tmp, res_id, &raw, &raw_len);
    if (rc != PORT_WORLD_OK) {
        port_world_close(&tmp);
        return rc;
    }

    const ResLayout *pl = NULL;
    int kind = 0;
    if (raw_len == (size_t)PlayerLayout_M32.dsize) {
        pl = &PlayerLayout_M32;
        kind = 32;
    } else if (raw_len == (size_t)PlayerLayout_M64.dsize) {
        pl = &PlayerLayout_M64;
        kind = 64;
    } else {
        free(raw);
        port_world_close(&tmp);
        return PORT_WORLD_ERR_BAD_FORMAT;
    }

    Player decoded_player;
    size_t dec_bytes = 0;
    rc = world_res_decode_into(raw, raw_len, pl, &decoded_player, sizeof(decoded_player), &dec_bytes);
    free(raw);
    port_world_close(&tmp);
    if (rc != PORT_WORLD_OK) {
        return rc;
    }

    if (out_layout_kind != NULL) {
        *out_layout_kind = kind;
    }
    if (out_level != NULL) {
        *out_level = decoded_player.level;
    }
    if (out_rep != NULL) {
        *out_rep = (uint16_t)decoded_player.rep;
    }
    return PORT_WORLD_OK;
}

// -----------------------------------------------------------------------------
// Bind decoded real world into M14 software fr* renderer and capture deterministic CRC
// -----------------------------------------------------------------------------
static int world_render_bound_camera(PortScene *scene, const PortWorld *world, int yaw_fixang,
                                     uint32_t *out_crc32) {
    if (scene == NULL || !scene->initialized || world == NULL || !world->level_loaded) {
        return PORT_WORLD_ERR_INVALID;
    }

    MapElem *cell = MAP_GET_XY(world->summary.cam_tile_x, world->summary.cam_tile_y);
    fix flr_z = fix_from_map_height(me_height_flr(cell));
    fix ceil_z = fix_from_map_height(me_height_ceil(cell));
    fix eye_z = flr_z + ((ceil_z - flr_z) >> 1);

    fix coor[CAM_COOR_CNT];
    fix args[CAM_ARGS_CNT];
    coor[0] = fix_make(world->summary.cam_tile_x, 0x8000);
    coor[1] = fix_make(world->summary.cam_tile_y, 0x8000);
    coor[2] = eye_z;
    coor[3] = (fixang)(yaw_fixang & 0xFFFF);
    coor[4] = 0;
    coor[5] = 0;
    memset(args, 0, sizeof(args));

    cams cam;
    fr_camera_create(&cam, CAMTYPE_ABS, 0, coor, args);
    fr_compile_restart(global_fullmap);

    port_canvas_clear(scene->sink_canvas, 0);
    fauxrend_context *fc = (fauxrend_context *)scene->main_view;
    fc->camptr = &cam;
    fc->flags = FR_DOUBLEB_MASK | FR_OWNBITS_MASK;

    // Route Fast_Slot_Copy via port_scene_render_room? No, use fr_rend with sink already bound in scene.c
    // Call port_scene_render_room? That uses scene_set_camera; instead call fr_set_global_callbacks?
    // Wait: scene_draw_func & s_sink_canvas live inside scene.c, so we set _sr/cam via fr_rend after
    // restoring scene's sink? Wait: scene.c clears s_sink_canvas when port_scene_render_room exits, so
    // bind our own local blit hook cleanly only during real world capture, then restore scene's!
    extern int (*_fr_glob_draw_call)(void *dest_canvas, void *dest_bm, int x, int y, int flags);
    (void)_fr_glob_draw_call;

    int rc = fr_rend(scene->main_view);
    if (rc < 0) {
        return PORT_WORLD_ERR_IO;
    }

    // Copy rendered _fr->draw_canvas directly to sink_canvas cleanly using 2D_LIB
    gr_push_canvas(&scene->sink_canvas->canvas);
    gr_set_cliprect(0, 0, (short)scene->sink_canvas->width, (short)scene->sink_canvas->height);
    gr_ubitmap(&_fr->draw_canvas.bm, 0, 0);
    gr_pop_canvas();

    if (out_crc32 != NULL) {
        *out_crc32 = port_canvas_indexed_crc32(scene->sink_canvas);
    }
    return PORT_WORLD_OK;
}

// Write a minimal corrupt LG Res File v2 fixture to test safe rejection without leaks
static void world_write_u16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void world_write_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static int world_write_corrupt_file(const char *file_path) {
    uint8_t buf[256];
    memset(buf, 0, sizeof(buf));
    memcpy(buf, "LG Res File v2\r\n", 16);
    uint32_t data_off = 128;
    uint32_t dir_off = 136;
    world_write_u32(buf + 124, dir_off);
    // Entry 4102 payload: invalid map_version = 99
    world_write_u32(buf + data_off, 99u);
    // Directory at dir_off: 1 entry
    world_write_u16(buf + dir_off, 1u);
    world_write_u32(buf + dir_off + 2, data_off);
    uint8_t *ent = buf + dir_off + 6;
    world_write_u16(ent + 0, 4102u);
    world_write_u32(ent + 2, 4u);          // size=4, flags=0
    world_write_u32(ent + 6, (48u << 24) | 4u);

    FILE *fp = fopen(file_path, "wb");
    if (fp == NULL) {
        return -1;
    }
    size_t put = fwrite(buf, 1, sizeof(buf), fp);
    fclose(fp);
    return (put == sizeof(buf)) ? 0 : -2;
}

int port_world_run_self_test(const char *read_root, const char *write_root,
                             bool present_on_ge, char *out_buf, size_t out_cap) {
    const char *rroot = (read_root != NULL) ? read_root : ".";
    const char *wroot = (write_root != NULL) ? write_root : ".";

    // 1. Corrupt map + corrupt LZW rejection test (must reject cleanly and leave state zeroed)
    char bad_base[PORT_PATH_MAX];
    char bad_data[PORT_PATH_MAX + 16];
    char bad_save[PORT_PATH_MAX + 16];
    char bad_file[PORT_PATH_MAX + 32];
    if (snprintf(bad_base, sizeof(bad_base), "%s_bad", wroot) >= (int)sizeof(bad_base) ||
        snprintf(bad_data, sizeof(bad_data), "%s/data", bad_base) >= (int)sizeof(bad_data) ||
        snprintf(bad_save, sizeof(bad_save), "%s/save", bad_base) >= (int)sizeof(bad_save) ||
        snprintf(bad_file, sizeof(bad_file), "%s/m15_bad.dat", bad_data) >= (int)sizeof(bad_file)) {
        snprintf(out_buf, out_cap, "WORLD_ERR: bad fixture path too long\n");
        return -1;
    }
    mkdir(bad_base, 0777);
    mkdir(bad_data, 0777);
    mkdir(bad_save, 0777);

    if (world_write_corrupt_file(bad_file) != 0) {
        snprintf(out_buf, out_cap, "WORLD_ERR: bad fixture write failed at %s\n", bad_file);
        return -1;
    }
    PortPaths bad_paths;
    PortPathsConfig bad_cfg = {bad_base, bad_save, false};
    int bad_paths_rc = port_paths_init(&bad_paths, &bad_cfg);
    PortWorld bad_w;
    int bad_open_rc = (bad_paths_rc == PORT_PATH_OK) ? port_world_open(&bad_w, &bad_paths, "m15_bad.dat") : -9;
    int bad_lvl_rc = (bad_open_rc == PORT_WORLD_OK) ? port_world_load_level(&bad_w, 1) : bad_open_rc;
    port_world_close(&bad_w);
    port_paths_shutdown(&bad_paths);
    remove(bad_file);
    rmdir(bad_data);
    rmdir(bad_save);
    rmdir(bad_base);

    uint8_t bad_lzw_src[4] = {0x48u, 0x00u, 0xAAu, 0x55u}; // 14-bit code 0x1200 (>= 256 on first symbol -> corrupt)
    uint8_t bad_lzw_dst[32];
    uint8_t lzw_tmp[WORLD_LZW_WORK_BYTES];
    size_t bad_lzw_got = 0;
    int bad_lzw_rc = port_world_lzw_expand_safe(bad_lzw_src, 2, bad_lzw_dst, sizeof(bad_lzw_dst),
                                                lzw_tmp, &bad_lzw_got);

    if (bad_open_rc != PORT_WORLD_OK || bad_lvl_rc >= 0 || bad_lzw_rc >= 0) {
        snprintf(out_buf, out_cap, "WORLD_ERR: corrupt reject failed (%d,%d,%d)\n",
                 bad_open_rc, bad_lvl_rc, bad_lzw_rc);
        return -3;
    }

    // 2. Real Shockolate ARCHIVE.DAT test (required in M15.cmake and when private data is mounted)
    PortPaths paths;
    PortPathsConfig pcfg = {rroot, rroot, true};
    bool has_paths = (port_paths_init(&paths, &pcfg) == PORT_PATH_OK);
    PortFile probe;
    bool has_archive = (has_paths && port_file_open(&paths, "ARCHIVE.DAT", PORT_OPEN_READ, &probe) == PORT_PATH_OK);
    if (has_archive) {
        port_file_close(&probe);
    } else {
        if (has_paths) {
            port_paths_shutdown(&paths);
        }
        int written = snprintf(out_buf, out_cap,
                               "WORLD_MODE: NO_PRIVATE_ARCHIVE (corrupt=%d lzw_bad=%d)\n",
                               bad_lvl_rc, bad_lzw_rc);
        return (written < 0 || (size_t)written >= out_cap) ? -4 : 0;
    }

    static uint8_t s_world_pixels[320 * 200];
    PortCanvas cnv;
    if (port_canvas_init(&cnv, 320, 200, 320, s_world_pixels, sizeof(s_world_pixels)) != 0) {
        snprintf(out_buf, out_cap, "WORLD_ERR: canvas init failed\n");
        return -5;
    }
    PortScene scene;
    if (port_scene_init(&scene, &cnv, 320, 200) != 0) {
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "WORLD_ERR: scene init failed\n");
        return -6;
    }

    PortWorld w;
    if (port_world_open(&w, &paths, "ARCHIVE.DAT") != PORT_WORLD_OK) {
        port_scene_shutdown(&scene);
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "WORLD_ERR: ARCHIVE.DAT open failed\n");
        return -7;
    }

    // Pass 1: Level 1
    int l1_rc = port_world_load_level(&w, 1);
    if (l1_rc != PORT_WORLD_OK) {
        port_world_close(&w);
        port_scene_shutdown(&scene);
        port_canvas_shutdown(&cnv);
        port_paths_shutdown(&paths);
        snprintf(out_buf, out_cap, "WORLD_ERR: Level 1 load failed rc=%d sz=(%u,%u) shft=(%u,%u,%u)\n",
                 l1_rc, (unsigned)w.summary.x_size, (unsigned)w.summary.y_size,
                 (unsigned)w.summary.x_shft, (unsigned)w.summary.y_shft, (unsigned)w.summary.z_shft);
        return -8;
    }
    PortWorldSummary s1_first = w.summary;
    uint32_t crc1_first = 0;
    if (world_render_bound_camera(&scene, &w, 0x0000, &crc1_first) != PORT_WORLD_OK) {
        port_world_close(&w);
        port_scene_shutdown(&scene);
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "WORLD_ERR: Level 1 render failed\n");
        return -9;
    }

    // Pass 2: Cycle to Level 2
    if (port_world_load_level(&w, 2) != PORT_WORLD_OK) {
        port_world_close(&w);
        port_scene_shutdown(&scene);
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "WORLD_ERR: Level 2 cycle failed\n");
        return -10;
    }
    PortWorldSummary s2 = w.summary;
    uint32_t crc2 = 0;
    if (world_render_bound_camera(&scene, &w, 0x2000, &crc2) != PORT_WORLD_OK) {
        port_world_close(&w);
        port_scene_shutdown(&scene);
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "WORLD_ERR: Level 2 render failed\n");
        return -11;
    }

    // Pass 3: Cycle back and reload Level 1 a SECOND TIME -> verify exact repeatability!
    if (port_world_load_level(&w, 1) != PORT_WORLD_OK) {
        port_world_close(&w);
        port_scene_shutdown(&scene);
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "WORLD_ERR: Level 1 reload failed\n");
        return -12;
    }
    PortWorldSummary s1_second = w.summary;
    uint32_t crc1_second = 0;
    if (world_render_bound_camera(&scene, &w, 0x0000, &crc1_second) != PORT_WORLD_OK) {
        port_world_close(&w);
        port_scene_shutdown(&scene);
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "WORLD_ERR: Level 1 re-render failed\n");
        return -13;
    }

    // Present final Level 1 view through native GE if requested
    int pres_ok = 1;
    if (present_on_ge) {
        PortIndexedFrame frame;
        PortFrameStats stats;
        memset(&stats, 0, sizeof(stats));
        if (port_canvas_to_frame(&cnv, &frame) != 0 ||
            port_present_init(true) != PORT_FRAME_OK ||
            port_present_frame(&frame, &cnv.palette, false, &stats) != PORT_FRAME_OK) {
            pres_ok = 0;
        }
        port_present_shutdown();
    }

    port_world_close(&w);
    port_scene_shutdown(&scene);
    port_canvas_shutdown(&cnv);

    // Optional decode_player verification if CURRSAVE.DAT is also present alongside ARCHIVE.DAT
    int pl_kind = 0;
    uint8_t pl_lvl = 0;
    uint16_t pl_rep = 0;
    int pl_rc = port_world_decode_player_from_file(&paths, "CURRSAVE.DAT", 4001u, &pl_kind, &pl_lvl, &pl_rep);
    port_paths_shutdown(&paths);

    bool twice_ok = (s1_first.active_objects == s1_second.active_objects &&
                     s1_first.active_objrefs == s1_second.active_objrefs &&
                     s1_first.map_crc32 == s1_second.map_crc32 &&
                     s1_first.objs_crc32 == s1_second.objs_crc32 &&
                     s1_first.cam_tile_x == s1_second.cam_tile_x &&
                     s1_first.cam_tile_y == s1_second.cam_tile_y &&
                     crc1_first != 0 && crc1_first == crc1_second &&
                     crc2 != 0 && s2.map_crc32 != s1_first.map_crc32 && pres_ok);
    if (!twice_ok) {
        snprintf(out_buf, out_cap,
                 "WORLD_ERR: parity failed L1=(0x%08x,0x%08x,obj=%u) L1b=(0x%08x,0x%08x,obj=%u) L2=0x%08x\n",
                 (unsigned)crc1_first, (unsigned)s1_first.map_crc32, (unsigned)s1_first.active_objects,
                 (unsigned)crc1_second, (unsigned)s1_second.map_crc32, (unsigned)s1_second.active_objects,
                 (unsigned)crc2);
        return -14;
    }

    int written = snprintf(out_buf, out_cap,
                           "WORLD_MODE: ARCHIVE_LIVE (corrupt=%d lzw_bad=%d)\n"
                           "WORLD_L1: ver=%u/%u cam=(%d,%d) open=%u obj=%u ref=%u map=0x%08x objs=0x%08x room=0x%08x\n"
                           "WORLD_L2: ver=%u/%u cam=(%d,%d) open=%u obj=%u ref=%u map=0x%08x room=0x%08x\n"
                           "WORLD_RELOAD: room=0x%08x map=0x%08x pl=(%d,%d,lvl=%u)\n",
                           bad_lvl_rc, bad_lzw_rc,
                           (unsigned)s1_first.map_version, (unsigned)s1_first.object_version,
                           (int)s1_first.cam_tile_x, (int)s1_first.cam_tile_y,
                           (unsigned)s1_first.open_tiles, (unsigned)s1_first.active_objects,
                           (unsigned)s1_first.active_objrefs, (unsigned)s1_first.map_crc32,
                           (unsigned)s1_first.objs_crc32, (unsigned)crc1_first,
                           (unsigned)s2.map_version, (unsigned)s2.object_version,
                           (int)s2.cam_tile_x, (int)s2.cam_tile_y,
                           (unsigned)s2.open_tiles, (unsigned)s2.active_objects,
                           (unsigned)s2.active_objrefs, (unsigned)s2.map_crc32, (unsigned)crc2,
                           (unsigned)crc1_second, (unsigned)s1_second.map_crc32,
                           pl_rc, pl_kind, (unsigned)pl_lvl);
    if (written < 0 || (size_t)written >= out_cap) {
        return -15;
    }
    return 0;
}

#ifdef SHOCKOLATE_WORLD_HOST_MAIN
int main(int argc, char **argv) {
    const char *rroot = (argc > 1) ? argv[1] : "game/SSHOCK";
    const char *wroot = (argc > 2) ? argv[2] : ".port/tmp/M15_host_w";
    char buf[1024];
    int rc = port_world_run_self_test(rroot, wroot, true, buf, sizeof(buf));
    if (rc != 0) {
        fprintf(stderr, "WORLD_TEST: FAIL (%d)\n%s", rc, buf);
        return 1;
    }
    printf("%sWORLD_TEST: PASS (0)\n", buf);
    return 0;
}
#endif

#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
