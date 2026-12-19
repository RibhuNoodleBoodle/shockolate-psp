#include "port/storage.h"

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
#include "fix.h"
#include "player.h"
#include "port/frame.h"
#include "port/world.h"
#include "wares.h"

// Reuse upstream PlayerLayout_M32 / PlayerLayout_M64 tables compiled in world.c
extern const ResLayout PlayerLayout_M32;
extern const ResLayout PlayerLayout_M64;

#define ST_RES_ID_COMMENT 4000u
#define ST_RES_ID_PLAYER 4001u
#define ST_RES_ID_MAP_VER 4100u
#define ST_RES_ID_MAP_CRC 4101u

static void st_put_u16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void st_put_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static uint16_t st_get_u16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t st_get_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint32_t st_crc32_bytes(const uint8_t *buf, size_t len) {
    return port_frame_crc32(buf, len);
}

static int st_read_file_exact(const char *abs_path, uint8_t **out_buf, size_t *out_len) {
    FILE *fp = fopen(abs_path, "rb");
    if (fp == NULL) {
        return PORT_STORAGE_ERR_IO;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return PORT_STORAGE_ERR_IO;
    }
    long sz = ftell(fp);
    if (sz < 0 || sz > (1024L * 1024L)) {
        fclose(fp);
        return PORT_STORAGE_ERR_BAD_FORMAT;
    }
    rewind(fp);
    uint8_t *buf = (uint8_t *)malloc((size_t)(sz > 0 ? sz : 1));
    if (buf == NULL) {
        fclose(fp);
        return PORT_STORAGE_ERR_IO;
    }
    if (sz > 0 && fread(buf, 1, (size_t)sz, fp) != (size_t)sz) {
        free(buf);
        fclose(fp);
        return PORT_STORAGE_ERR_IO;
    }
    fclose(fp);
    *out_buf = buf;
    *out_len = (size_t)sz;
    return PORT_STORAGE_OK;
}

static int st_build_sibling_paths(const PortPaths *paths, const char *rel_name, char *abs_target,
                                  size_t tcap, char *abs_tmp, size_t mcap, char *abs_bak,
                                  size_t bcap) {
    if (port_paths_resolve_write(paths, rel_name, abs_target, tcap) != PORT_PATH_OK) {
        return PORT_STORAGE_ERR_INVALID;
    }
    if (snprintf(abs_tmp, mcap, "%s.tmp", abs_target) >= (int)mcap ||
        snprintf(abs_bak, bcap, "%s.bak", abs_target) >= (int)bcap) {
        return PORT_STORAGE_ERR_INVALID;
    }
    return PORT_STORAGE_OK;
}

static int st_copy_raw_file(const char *src_path, const char *dst_path) {
    uint8_t *buf = NULL;
    size_t len = 0u;
    int rc = st_read_file_exact(src_path, &buf, &len);
    if (rc != PORT_STORAGE_OK) {
        return rc;
    }
    FILE *fp = fopen(dst_path, "wb");
    if (fp == NULL) {
        free(buf);
        return PORT_STORAGE_ERR_IO;
    }
    size_t wr = (len > 0u) ? fwrite(buf, 1, len, fp) : 0u;
    int cl = fclose(fp);
    free(buf);
    return (wr == len && cl == 0) ? PORT_STORAGE_OK : PORT_STORAGE_ERR_IO;
}

// Encode a Player struct using exact Shockolate ResField descriptors (M32 or M64)
static int st_encode_layout(const ResLayout *layout, const uint8_t *src_mem, uint8_t **out_disk,
                            size_t *out_len) {
    if (layout == NULL || src_mem == NULL || layout->dsize == 0u) {
        return PORT_STORAGE_ERR_INVALID;
    }
    uint8_t *disk = (uint8_t *)calloc(1u, layout->dsize);
    if (disk == NULL) {
        return PORT_STORAGE_ERR_IO;
    }
    uint8_t *dp = disk;
    const uint8_t *dp_end = disk + layout->dsize;
    const ResField *field = layout->fields;

    while (field->type != RFFT_END) {
        const uint8_t *mp = src_mem + field->offset;
        if (field->type > RFFT_BIN_BASE) {
            size_t binsize = (size_t)(field->type - RFFT_BIN_BASE);
            if ((size_t)(dp_end - dp) < binsize) {
                free(disk);
                return PORT_STORAGE_ERR_BAD_FORMAT;
            }
            memcpy(dp, mp, binsize);
            dp += binsize;
        } else {
            switch (field->type) {
            case RFFT_PAD:
                if ((size_t)(dp_end - dp) < (size_t)field->offset) {
                    free(disk);
                    return PORT_STORAGE_ERR_BAD_FORMAT;
                }
                dp += field->offset;
                break;
            case RFFT_UINT8:
                if ((size_t)(dp_end - dp) < 1u) {
                    free(disk);
                    return PORT_STORAGE_ERR_BAD_FORMAT;
                }
                *dp++ = *mp;
                break;
            case RFFT_UINT16: {
                if ((size_t)(dp_end - dp) < 2u) {
                    free(disk);
                    return PORT_STORAGE_ERR_BAD_FORMAT;
                }
                uint16_t v = 0;
                memcpy(&v, mp, 2u);
                st_put_u16(dp, v);
                dp += 2;
                break;
            }
            case RFFT_UINT32: {
                if ((size_t)(dp_end - dp) < 4u) {
                    free(disk);
                    return PORT_STORAGE_ERR_BAD_FORMAT;
                }
                uint32_t v = 0;
                memcpy(&v, mp, 4u);
                st_put_u32(dp, v);
                dp += 4;
                break;
            }
            case RFFT_INTPTR: {
                if ((size_t)(dp_end - dp) < 4u) {
                    free(disk);
                    return PORT_STORAGE_ERR_BAD_FORMAT;
                }
                uintptr_t pv = 0;
                memcpy(&pv, mp, sizeof(pv));
                st_put_u32(dp, (uint32_t)pv);
                dp += 4;
                break;
            }
            default:
                free(disk);
                return PORT_STORAGE_ERR_BAD_FORMAT;
            }
        }
        field++;
    }

    *out_disk = disk;
    *out_len = layout->dsize;
    return PORT_STORAGE_OK;
}

static int st_decode_layout(const ResLayout *layout, const uint8_t *disk, size_t disk_len,
                            uint8_t *dst_mem, size_t mem_cap) {
    if (layout == NULL || disk == NULL || dst_mem == NULL || disk_len < layout->dsize ||
        mem_cap < layout->msize) {
        return PORT_STORAGE_ERR_BAD_FORMAT;
    }
    memset(dst_mem, 0, mem_cap);
    const uint8_t *dp = disk;
    const uint8_t *dp_end = disk + disk_len;
    const ResField *field = layout->fields;

    while (field->type != RFFT_END) {
        uint8_t *mp = dst_mem + field->offset;
        if (field->type > RFFT_BIN_BASE) {
            size_t binsize = (size_t)(field->type - RFFT_BIN_BASE);
            if ((size_t)(dp_end - dp) < binsize) {
                return PORT_STORAGE_ERR_BAD_FORMAT;
            }
            memcpy(mp, dp, binsize);
            dp += binsize;
        } else {
            switch (field->type) {
            case RFFT_PAD:
                if ((size_t)(dp_end - dp) < (size_t)field->offset) {
                    return PORT_STORAGE_ERR_BAD_FORMAT;
                }
                dp += field->offset;
                break;
            case RFFT_UINT8:
                if ((size_t)(dp_end - dp) < 1u) {
                    return PORT_STORAGE_ERR_BAD_FORMAT;
                }
                *mp = *dp++;
                break;
            case RFFT_UINT16: {
                if ((size_t)(dp_end - dp) < 2u) {
                    return PORT_STORAGE_ERR_BAD_FORMAT;
                }
                uint16_t v = st_get_u16(dp);
                memcpy(mp, &v, 2u);
                dp += 2;
                break;
            }
            case RFFT_UINT32: {
                if ((size_t)(dp_end - dp) < 4u) {
                    return PORT_STORAGE_ERR_BAD_FORMAT;
                }
                uint32_t v = st_get_u32(dp);
                memcpy(mp, &v, 4u);
                dp += 4;
                break;
            }
            case RFFT_INTPTR: {
                if ((size_t)(dp_end - dp) < 4u) {
                    return PORT_STORAGE_ERR_BAD_FORMAT;
                }
                uintptr_t pv = (uintptr_t)st_get_u32(dp);
                memcpy(mp, &pv, sizeof(pv));
                dp += 4;
                break;
            }
            default:
                return PORT_STORAGE_ERR_BAD_FORMAT;
            }
        }
        field++;
    }
    return PORT_STORAGE_OK;
}

int port_storage_write_atomic(const PortPaths *paths, const char *rel_name, const uint8_t *data,
                              size_t len, PortStorageFault fault, bool keep_backup) {
    if (paths == NULL || rel_name == NULL || data == NULL || len == 0u) {
        return PORT_STORAGE_ERR_INVALID;
    }

    char abs_target[PORT_PATH_MAX];
    char abs_tmp[PORT_PATH_MAX + 8];
    char abs_bak[PORT_PATH_MAX + 8];
    if (st_build_sibling_paths(paths, rel_name, abs_target, sizeof(abs_target), abs_tmp,
                               sizeof(abs_tmp), abs_bak, sizeof(abs_bak)) != PORT_STORAGE_OK) {
        return PORT_STORAGE_ERR_INVALID;
    }

    uint32_t expected_crc = st_crc32_bytes(data, len);

    // 1. Write to temporary sibling
    FILE *fp = fopen(abs_tmp, "wb");
    if (fp == NULL) {
        return PORT_STORAGE_ERR_IO;
    }
    if (fault == PORT_STORAGE_FAULT_FULL_DISK) {
        // Simulate partial write + ENOSPC: flush partial bytes, remove tmp, keep target untouched
        size_t partial = (len > 16u) ? 16u : (len / 2u);
        if (partial > 0u) {
            (void)fwrite(data, 1, partial, fp);
        }
        fclose(fp);
        unlink(abs_tmp);
        return PORT_STORAGE_ERR_FULL_DISK;
    }

    size_t write_len = (fault == PORT_STORAGE_FAULT_INTERRUPTED) ? (len / 2u) : len;
    size_t wr = (write_len > 0u) ? fwrite(data, 1, write_len, fp) : 0u;
    int cl = fclose(fp);
    if (wr != write_len || cl != 0) {
        unlink(abs_tmp);
        return PORT_STORAGE_ERR_IO;
    }

    // 2. Reopen temporary sibling, close after full byte + CRC32 verification
    uint8_t *verify_buf = NULL;
    size_t verify_len = 0u;
    if (st_read_file_exact(abs_tmp, &verify_buf, &verify_len) != PORT_STORAGE_OK) {
        unlink(abs_tmp);
        return PORT_STORAGE_ERR_VERIFY;
    }
    uint32_t actual_crc = st_crc32_bytes(verify_buf, verify_len);
    bool verified = (verify_len == len && actual_crc == expected_crc);
    free(verify_buf);
    if (!verified) {
        unlink(abs_tmp);
        return PORT_STORAGE_ERR_VERIFY;
    }

    // 3. Retain known-good backup of existing target before replacing
    if (keep_backup) {
        struct stat sb;
        if (stat(abs_target, &sb) == 0 && sb.st_size > 0) {
            if (st_copy_raw_file(abs_target, abs_bak) != PORT_STORAGE_OK) {
                unlink(abs_tmp);
                return PORT_STORAGE_ERR_IO;
            }
        }
    }

    // 4. Replace target cleanly (unlink before rename for FatFS PSP compatibility)
    (void)unlink(abs_target);
    if (rename(abs_tmp, abs_target) != 0) {
        if (st_copy_raw_file(abs_tmp, abs_target) != PORT_STORAGE_OK) {
            unlink(abs_tmp);
            return PORT_STORAGE_ERR_IO;
        }
        unlink(abs_tmp);
    }
    return PORT_STORAGE_OK;
}

int port_storage_recover_backup(const PortPaths *paths, const char *rel_name) {
    if (paths == NULL || rel_name == NULL) {
        return PORT_STORAGE_ERR_INVALID;
    }
    char abs_target[PORT_PATH_MAX];
    char abs_tmp[PORT_PATH_MAX + 8];
    char abs_bak[PORT_PATH_MAX + 8];
    if (st_build_sibling_paths(paths, rel_name, abs_target, sizeof(abs_target), abs_tmp,
                               sizeof(abs_tmp), abs_bak, sizeof(abs_bak)) != PORT_STORAGE_OK) {
        return PORT_STORAGE_ERR_INVALID;
    }
    (void)unlink(abs_tmp);
    struct stat sb;
    if (stat(abs_bak, &sb) != 0 || sb.st_size <= 0) {
        return PORT_STORAGE_ERR_NO_BACKUP;
    }
    return st_copy_raw_file(abs_bak, abs_target);
}

int port_storage_save_prefs(const PortPaths *paths, const PortPrefs *prefs,
                            PortStorageFault fault) {
    if (paths == NULL || prefs == NULL) {
        return PORT_STORAGE_ERR_INVALID;
    }
    char txt[256];
    int n = snprintf(txt, sizeof(txt),
                     "language = %u\n"
                     "capture_mouse = %d\n"
                     "invert_mouse_y = %d\n"
                     "music_volume = %u\n"
                     "sfx_volume = %u\n"
                     "alog_volume = %u\n"
                     "detail = %u\n",
                     (unsigned)prefs->language, prefs->capture_mouse ? 1 : 0,
                     prefs->invert_mouse_y ? 1 : 0, (unsigned)prefs->music_vol,
                     (unsigned)prefs->sfx_vol, (unsigned)prefs->alog_vol, (unsigned)prefs->detail);
    if (n <= 0 || (size_t)n >= sizeof(txt)) {
        return PORT_STORAGE_ERR_INVALID;
    }
    return port_storage_write_atomic(paths, "prefs.txt", (const uint8_t *)txt, (size_t)n, fault,
                                     true);
}

int port_storage_load_prefs(const PortPaths *paths, PortPrefs *out_prefs) {
    if (paths == NULL || out_prefs == NULL) {
        return PORT_STORAGE_ERR_INVALID;
    }
    char abs_target[PORT_PATH_MAX];
    if (port_paths_resolve_write(paths, "prefs.txt", abs_target, sizeof(abs_target)) !=
        PORT_PATH_OK) {
        return PORT_STORAGE_ERR_INVALID;
    }
    uint8_t *raw = NULL;
    size_t len = 0u;
    int rc = st_read_file_exact(abs_target, &raw, &len);
    if (rc != PORT_STORAGE_OK) {
        return rc;
    }
    char *str = (char *)malloc(len + 1u);
    if (str == NULL) {
        free(raw);
        return PORT_STORAGE_ERR_IO;
    }
    memcpy(str, raw, len);
    str[len] = '\0';
    free(raw);

    memset(out_prefs, 0, sizeof(*out_prefs));
    unsigned lang = 0, cap = 0, inv = 0, mvol = 0, svol = 0, avol = 0, det = 0;
    if (sscanf(str,
               "language = %u\ncapture_mouse = %u\ninvert_mouse_y = %u\n"
               "music_volume = %u\nsfx_volume = %u\nalog_volume = %u\ndetail = %u\n",
               &lang, &cap, &inv, &mvol, &svol, &avol, &det) != 7) {
        free(str);
        return PORT_STORAGE_ERR_BAD_FORMAT;
    }
    free(str);
    out_prefs->language = (uint8_t)lang;
    out_prefs->capture_mouse = (cap != 0u);
    out_prefs->invert_mouse_y = (inv != 0u);
    out_prefs->music_vol = (uint8_t)mvol;
    out_prefs->sfx_vol = (uint8_t)svol;
    out_prefs->alog_vol = (uint8_t)avol;
    out_prefs->detail = (uint8_t)det;
    return PORT_STORAGE_OK;
}

// Package comment (4000), Player M32/M64 (4001), Map Ver (4100), Map CRC (4101) inside LG Res File v2
int port_storage_save_game(const PortPaths *paths, const char *rel_archive,
                           const PortSaveSnapshot *snap, bool enhanced_m64,
                           PortStorageFault fault) {
    if (paths == NULL || rel_archive == NULL || snap == NULL) {
        return PORT_STORAGE_ERR_INVALID;
    }

    Player plr;
    memset(&plr, 0, sizeof(plr));
    snprintf(plr.name, sizeof(plr.name), "%s", snap->player_name);
    plr.level = snap->level;
    plr.rep = snap->rep;
    plr.hit_points = snap->hit_points;
    plr.game_time = snap->game_time;
    plr.weapons[0].type = snap->weapon_type0;
    plr.weapons[0].ammo = snap->weapon_ammo0;
    plr.hardwarez[HARDWARE_LANTERN] = snap->hardware_lantern;
    plr.questvars[4] = snap->questvar_4;
    plr.questbits[0] = snap->questbit_mask0;

    const ResLayout *layout = enhanced_m64 ? &PlayerLayout_M64 : &PlayerLayout_M32;
    uint8_t *pl_bytes = NULL;
    size_t pl_len = 0u;
    if (st_encode_layout(layout, (const uint8_t *)&plr, &pl_bytes, &pl_len) != PORT_STORAGE_OK) {
        return PORT_STORAGE_ERR_BAD_FORMAT;
    }

    uint8_t map_info[12];
    st_put_u32(map_info + 0, snap->map_x_size);
    st_put_u32(map_info + 4, snap->map_y_size);
    st_put_u32(map_info + 8, snap->map_tile_crc);

    uint32_t ver = 11u;
    uint8_t ver_bytes[4];
    st_put_u32(ver_bytes, ver);

    size_t cmt_len = strlen(snap->comment) + 1u;
    uint32_t data_off = 128u;
    uint32_t off0 = data_off;
    uint32_t off1 = off0 + (uint32_t)cmt_len;
    uint32_t off2 = off1 + (uint32_t)pl_len;
    uint32_t off3 = off2 + 4u;
    uint32_t dir_off = off3 + 12u;
    uint32_t dir_size = 6u + 4u * 10u; // 4 entries * 10-byte ResDirEntry
    uint32_t total_len = dir_off + dir_size + 4u;

    uint8_t *res = (uint8_t *)calloc(1u, total_len);
    if (res == NULL) {
        free(pl_bytes);
        return PORT_STORAGE_ERR_IO;
    }

    memcpy(res, "LG Res File v2\r\n", 16u);
    st_put_u32(res + 124u, dir_off);
    memcpy(res + off0, snap->comment, cmt_len);
    memcpy(res + off1, pl_bytes, pl_len);
    memcpy(res + off2, ver_bytes, 4u);
    memcpy(res + off3, map_info, 12u);
    free(pl_bytes);

    st_put_u16(res + dir_off + 0u, 4u);
    st_put_u32(res + dir_off + 2u, data_off);

    const uint16_t ids[4] = {ST_RES_ID_COMMENT, ST_RES_ID_PLAYER, ST_RES_ID_MAP_VER,
                             ST_RES_ID_MAP_CRC};
    const uint32_t szs[4] = {(uint32_t)cmt_len, (uint32_t)pl_len, 4u, 12u};
    for (int i = 0; i < 4; i++) {
        uint8_t *ent = res + dir_off + 6u + (size_t)i * 10u;
        st_put_u16(ent + 0u, ids[i]);
        // size[3] + flags[1] (RTYPE=0 / 48=APP in upper byte of csize word)
        ent[2] = (uint8_t)(szs[i] & 0xFFu);
        ent[3] = (uint8_t)((szs[i] >> 8) & 0xFFu);
        ent[4] = (uint8_t)((szs[i] >> 16) & 0xFFu);
        ent[5] = 0u;
        ent[6] = (uint8_t)(szs[i] & 0xFFu);
        ent[7] = (uint8_t)((szs[i] >> 8) & 0xFFu);
        ent[8] = (uint8_t)((szs[i] >> 16) & 0xFFu);
        ent[9] = 48u;
    }

    // Trailing integrity CRC covering whole LG Res payload
    uint32_t payload_crc = st_crc32_bytes(res, dir_off + dir_size);
    st_put_u32(res + dir_off + dir_size, payload_crc);

    int wrc = port_storage_write_atomic(paths, rel_archive, res, total_len, fault, true);
    free(res);
    return wrc;
}

int port_storage_load_game(const PortPaths *paths, const char *rel_archive,
                           PortSaveSnapshot *out_snap) {
    if (paths == NULL || rel_archive == NULL || out_snap == NULL) {
        return PORT_STORAGE_ERR_INVALID;
    }
    char abs_target[PORT_PATH_MAX];
    if (port_paths_resolve_write(paths, rel_archive, abs_target, sizeof(abs_target)) !=
        PORT_PATH_OK) {
        return PORT_STORAGE_ERR_INVALID;
    }
    uint8_t *buf = NULL;
    size_t len = 0u;
    int rc = st_read_file_exact(abs_target, &buf, &len);
    if (rc != PORT_STORAGE_OK) {
        return rc;
    }
    if (len < 136u || memcmp(buf, "LG Res File v2\r\n", 16u) != 0) {
        free(buf);
        return PORT_STORAGE_ERR_BAD_FORMAT;
    }
    uint32_t dir_off = st_get_u32(buf + 124u);
    if (dir_off < 128u || (size_t)dir_off + 6u + 40u + 4u > len) {
        free(buf);
        return PORT_STORAGE_ERR_BAD_FORMAT;
    }
    uint32_t expected_crc = st_get_u32(buf + dir_off + 46u);
    if (st_crc32_bytes(buf, dir_off + 46u) != expected_crc) {
        free(buf);
        return PORT_STORAGE_ERR_VERIFY;
    }

    uint16_t num_entries = st_get_u16(buf + dir_off);
    uint32_t cursor = st_get_u32(buf + dir_off + 2u);
    memset(out_snap, 0, sizeof(*out_snap));

    for (uint16_t i = 0; i < num_entries; i++) {
        const uint8_t *ent = buf + dir_off + 6u + (size_t)i * 10u;
        uint16_t id = st_get_u16(ent);
        uint32_t sz = (uint32_t)ent[2] | ((uint32_t)ent[3] << 8) | ((uint32_t)ent[4] << 16);
        if ((size_t)cursor + (size_t)sz > (size_t)dir_off) {
            free(buf);
            return PORT_STORAGE_ERR_BAD_FORMAT;
        }
        const uint8_t *data = buf + cursor;
        if (id == ST_RES_ID_COMMENT && sz > 0u) {
            size_t cp = (sz - 1u < 31u) ? (sz - 1u) : 31u;
            memcpy(out_snap->comment, data, cp);
            out_snap->comment[cp] = '\0';
        } else if (id == ST_RES_ID_PLAYER) {
            const ResLayout *pl = NULL;
            int kind = 0;
            if (sz == (uint32_t)PlayerLayout_M32.dsize) {
                pl = &PlayerLayout_M32;
                kind = 32;
            } else if (sz == (uint32_t)PlayerLayout_M64.dsize) {
                pl = &PlayerLayout_M64;
                kind = 64;
            } else {
                free(buf);
                return PORT_STORAGE_ERR_BAD_FORMAT;
            }
            Player dec;
            if (st_decode_layout(pl, data, sz, (uint8_t *)&dec, sizeof(dec)) != PORT_STORAGE_OK) {
                free(buf);
                return PORT_STORAGE_ERR_BAD_FORMAT;
            }
            snprintf(out_snap->player_name, sizeof(out_snap->player_name), "%s", dec.name);
            out_snap->level = dec.level;
            out_snap->rep = dec.rep;
            out_snap->hit_points = dec.hit_points;
            out_snap->game_time = dec.game_time;
            out_snap->weapon_type0 = dec.weapons[0].type;
            out_snap->weapon_ammo0 = dec.weapons[0].ammo;
            out_snap->hardware_lantern = dec.hardwarez[HARDWARE_LANTERN];
            out_snap->questvar_4 = (uint8_t)dec.questvars[4];
            out_snap->questbit_mask0 = dec.questbits[0];
            out_snap->layout_kind = kind;
        } else if (id == ST_RES_ID_MAP_CRC && sz == 12u) {
            out_snap->map_x_size = st_get_u32(data + 0u);
            out_snap->map_y_size = st_get_u32(data + 4u);
            out_snap->map_tile_crc = st_get_u32(data + 8u);
        }
        cursor += sz;
    }

    free(buf);
    return PORT_STORAGE_OK;
}

int port_storage_run_self_test(const char *read_root, const char *write_root, char *out_buf,
                               size_t out_cap) {
    if (out_buf == NULL || out_cap < 256) {
        return -1;
    }
    const char *rroot = (read_root != NULL) ? read_root : ".";
    const char *wroot = (write_root != NULL) ? write_root : ".";

    char rw_dir[PORT_PATH_MAX];
    snprintf(rw_dir, sizeof(rw_dir), "%s_store", wroot);
    mkdir(rw_dir, 0777);

    PortPaths paths;
    PortPathsConfig pcfg = {rroot, rw_dir, false};
    if (port_paths_init(&paths, &pcfg) != PORT_PATH_OK) {
        snprintf(out_buf, out_cap, "STORAGE_ERR: paths init failed (%s / %s)\n", rroot, rw_dir);
        return -2;
    }

    // 1. Settings write/load round-trip in writable tree
    PortPrefs prefs_in = {1u, true, true, 75u, 90u, 85u, 3u};
    PortPrefs prefs_out;
    int prc1 = port_storage_save_prefs(&paths, &prefs_in, PORT_STORAGE_FAULT_NONE);
    int prc2 = port_storage_load_prefs(&paths, &prefs_out);
    bool prefs_ok = (prc1 == PORT_STORAGE_OK && prc2 == PORT_STORAGE_OK &&
                     memcmp(&prefs_in, &prefs_out, sizeof(prefs_in)) == 0);

    // 2. Enhanced (M64) Desktop<->PSP save round-trip (inventory, quest, map, player)
    PortSaveSnapshot v1;
    memset(&v1, 0, sizeof(v1));
    snprintf(v1.comment, sizeof(v1.comment), "CITADEL_L1_ROUNDTRIP");
    snprintf(v1.player_name, sizeof(v1.player_name), "HACKER_2072");
    v1.level = 1u;
    v1.rep = 51u;
    v1.hit_points = 240u;
    v1.game_time = 123456u;
    v1.weapon_type0 = 3u;
    v1.weapon_ammo0 = 24u;
    v1.hardware_lantern = 2u;
    v1.questvar_4 = 9u;
    v1.questbit_mask0 = 0x5Au;
    v1.map_x_size = 64u;
    v1.map_y_size = 64u;
    v1.map_tile_crc = 0xEC3A1CC5u;

    int src1 = port_storage_save_game(&paths, "CURRSAVE.DAT", &v1, true, PORT_STORAGE_FAULT_NONE);
    PortSaveSnapshot v1_read;
    int lrc1 = port_storage_load_game(&paths, "CURRSAVE.DAT", &v1_read);
    bool m64_ok = (src1 == PORT_STORAGE_OK && lrc1 == PORT_STORAGE_OK &&
                   v1_read.layout_kind == 64 && strcmp(v1_read.player_name, v1.player_name) == 0 &&
                   v1_read.weapon_ammo0 == 24u && v1_read.hardware_lantern == 2u &&
                   v1_read.questvar_4 == 9u && v1_read.questbit_mask0 == 0x5Au &&
                   v1_read.map_tile_crc == 0xEC3A1CC5u);

    // 3. Simulated FULL DISK & INTERRUPTION during V2 overwrite must preserve V1 intact!
    PortSaveSnapshot v2 = v1;
    snprintf(v2.comment, sizeof(v2.comment), "CORRUPTED_V2_ATTEMPT");
    v2.hit_points = 10u;
    v2.questbit_mask0 = 0xFFu;
    int fd_rc = port_storage_save_game(&paths, "CURRSAVE.DAT", &v2, true,
                                       PORT_STORAGE_FAULT_FULL_DISK);
    int ir_rc = port_storage_save_game(&paths, "CURRSAVE.DAT", &v2, true,
                                       PORT_STORAGE_FAULT_INTERRUPTED);
    PortSaveSnapshot after_fault;
    int lrc_f = port_storage_load_game(&paths, "CURRSAVE.DAT", &after_fault);
    bool fault_safe = (fd_rc == PORT_STORAGE_ERR_FULL_DISK && ir_rc == PORT_STORAGE_ERR_VERIFY &&
                       lrc_f == PORT_STORAGE_OK && after_fault.hit_points == 240u &&
                       after_fault.questbit_mask0 == 0x5Au);

    // 4. Clean V2 replace -> creates V1 .bak -> corrupt CURRSAVE.DAT -> recover V1 backup cleanly!
    snprintf(v2.comment, sizeof(v2.comment), "CITADEL_V2_COMMIT");
    int v2_rc = port_storage_save_game(&paths, "CURRSAVE.DAT", &v2, true,
                                       PORT_STORAGE_FAULT_NONE);
    char abs_curr[PORT_PATH_MAX];
    port_paths_resolve_write(&paths, "CURRSAVE.DAT", abs_curr, sizeof(abs_curr));
    FILE *cor = fopen(abs_curr, "wb");
    if (cor != NULL) {
        static const char k_garb[] = "BROKEN_SAVE_WRITE";
        fwrite(k_garb, 1, sizeof(k_garb), cor);
        fclose(cor);
    }
    PortSaveSnapshot broken_try;
    int broken_rc = port_storage_load_game(&paths, "CURRSAVE.DAT", &broken_try);
    int rec_rc = port_storage_recover_backup(&paths, "CURRSAVE.DAT");
    PortSaveSnapshot rec_snap;
    int lrc_r = port_storage_load_game(&paths, "CURRSAVE.DAT", &rec_snap);
    bool backup_ok = (v2_rc == PORT_STORAGE_OK && broken_rc != PORT_STORAGE_OK &&
                      rec_rc == PORT_STORAGE_OK && lrc_r == PORT_STORAGE_OK &&
                      strcmp(rec_snap.comment, "CITADEL_L1_ROUNDTRIP") == 0);

    // 5. Legacy M32 fixture write & decode + real DATA/CURRSAVE.DAT legacy/enhanced decode
    int l32_w = port_storage_save_game(&paths, "LEGACY32.DAT", &v1, false,
                                       PORT_STORAGE_FAULT_NONE);
    PortSaveSnapshot l32_snap;
    int l32_r = port_storage_load_game(&paths, "LEGACY32.DAT", &l32_snap);
    int real_kind = 0;
    uint8_t real_lvl = 0;
    uint16_t real_rep = 0;
    int real_rc = port_world_decode_player_from_file(&paths, "CURRSAVE.DAT", 4001u,
                                                     &real_kind, &real_lvl, &real_rep);
    bool legacy_ok = (l32_w == PORT_STORAGE_OK && l32_r == PORT_STORAGE_OK &&
                      l32_snap.layout_kind == 32 && l32_snap.weapon_ammo0 == 24u &&
                      real_rc == PORT_WORLD_OK && (real_kind == 32 || real_kind == 64));

    if (!prefs_ok || !m64_ok || !fault_safe || !backup_ok || !legacy_ok) {
        snprintf(out_buf, out_cap,
                 "STORAGE_ERR: prefs=%d m64=%d fault=%d(%d,%d) bak=%d(%d,%d) leg=%d(k=%d,r=%d)\n",
                 (int)prefs_ok, (int)m64_ok, (int)fault_safe, fd_rc, ir_rc, (int)backup_ok,
                 broken_rc, rec_rc, (int)legacy_ok, real_kind, real_rc);
        return -3;
    }

    uint32_t rt_crc = st_crc32_bytes((const uint8_t *)&v1_read, sizeof(v1_read));
    int w = snprintf(
        out_buf, out_cap,
        "STORAGE_RT: prefs=%u/%u m64=%d inv=%u/%u qv=%u qb=0x%02x map=0x%08x crc=0x%08x\n"
        "STORAGE_SAFE: fd=%d ir=%d bak=%d leg32=%d real_save=M%d(lvl=%u)\n",
        (unsigned)prefs_out.music_vol, (unsigned)prefs_out.sfx_vol, v1_read.layout_kind,
        (unsigned)v1_read.weapon_ammo0, (unsigned)v1_read.hardware_lantern,
        (unsigned)v1_read.questvar_4, (unsigned)v1_read.questbit_mask0,
        (unsigned)v1_read.map_tile_crc, (unsigned)rt_crc, fd_rc, ir_rc, (int)backup_ok,
        l32_snap.layout_kind, real_kind, (unsigned)real_lvl);
    if (w < 0 || (size_t)w >= out_cap) {
        return -4;
    }
    return 0;
}

#ifdef SHOCKOLATE_STORAGE_HOST_MAIN
int main(int argc, char **argv) {
    const char *rroot = (argc > 1) ? argv[1] : ".";
    const char *wroot = (argc > 2) ? argv[2] : "m25host";
    char buf[1024];
    int rc = port_storage_run_self_test(rroot, wroot, buf, sizeof(buf));
    if (rc != 0) {
        fprintf(stderr, "STORAGE_TEST: FAIL (%d)\n%s", rc, buf);
        return 1;
    }
    printf("%sSTORAGE_TEST: PASS (0)\n", buf);
    return 0;
}
#endif
