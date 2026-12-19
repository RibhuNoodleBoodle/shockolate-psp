#include "port/resources.h"
#include "port/frame.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define RES_BMT_FLAT8 2u
#define RES_BMT_RSD8 4u
#define RES_RDF_LZW 0x01u
#define RES_MAX_DIM 1024

static uint16_t rd_u16_le(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static int16_t rd_i16_le(const uint8_t *p) {
    uint16_t u = rd_u16_le(p);
    int16_t s = 0;
    memcpy(&s, &u, sizeof(s));
    return s;
}

static uint32_t rd_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int32_t rd_i32_le(const uint8_t *p) {
    uint32_t u = rd_u32_le(p);
    int32_t s = 0;
    memcpy(&s, &u, sizeof(s));
    return s;
}

int port_res_rsd8_unpack_safe(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap,
                              size_t *out_written) {
    if (src == NULL || dst == NULL || out_written == NULL) {
        return PORT_RES_ERR_INVALID;
    }

    size_t si = 0;
    size_t di = 0;

    while (si < src_len) {
        uint8_t code = src[si++];
        if (code == 0x00u) {
            if (si + 2u > src_len) {
                return PORT_RES_ERR_TRUNCATED;
            }
            size_t count = (size_t)src[si++];
            uint8_t val = src[si++];
            if (di + count > dst_cap) {
                return PORT_RES_ERR_CORRUPT;
            }
            memset(dst + di, val, count);
            di += count;
        } else if (code < 0x80u) {
            size_t count = (size_t)code;
            if (si + count > src_len) {
                return PORT_RES_ERR_TRUNCATED;
            }
            if (di + count > dst_cap) {
                return PORT_RES_ERR_CORRUPT;
            }
            memcpy(dst + di, src + si, count);
            si += count;
            di += count;
        } else if (code > 0x80u) {
            size_t count = (size_t)(code & 0x7Fu);
            if (di + count > dst_cap) {
                return PORT_RES_ERR_CORRUPT;
            }
            memset(dst + di, 0, count);
            di += count;
        } else {
            // Long opcode (0x80)
            if (si + 2u > src_len) {
                return PORT_RES_ERR_TRUNCATED;
            }
            uint16_t longcode = rd_u16_le(src + si);
            si += 2u;
            if (longcode == 0u) {
                *out_written = di;
                return PORT_RES_OK;
            } else if (longcode < 0x8000u) {
                size_t count = (size_t)longcode;
                if (di + count > dst_cap) {
                    return PORT_RES_ERR_CORRUPT;
                }
                memset(dst + di, 0, count);
                di += count;
            } else if (longcode < 0xC000u) {
                size_t count = (size_t)(longcode & 0x7FFFu);
                if (si + count > src_len) {
                    return PORT_RES_ERR_TRUNCATED;
                }
                if (di + count > dst_cap) {
                    return PORT_RES_ERR_CORRUPT;
                }
                memcpy(dst + di, src + si, count);
                si += count;
                di += count;
            } else {
                size_t count = (size_t)(longcode & 0x3FFFu);
                if (si + 1u > src_len) {
                    return PORT_RES_ERR_TRUNCATED;
                }
                uint8_t val = src[si++];
                if (di + count > dst_cap) {
                    return PORT_RES_ERR_CORRUPT;
                }
                memset(dst + di, val, count);
                di += count;
            }
        }
    }

    // Reached end of input without 0x80 0x00 0x00 terminator -> truncated stream
    return PORT_RES_ERR_TRUNCATED;
}

int port_res_decode_framedesc(const uint8_t *raw, size_t raw_len, uint8_t *scratch, size_t scratch_cap,
                              size_t *out_scratch_used, PortResBitmap *out_bmp) {
    if (raw == NULL || out_bmp == NULL) {
        return PORT_RES_ERR_INVALID;
    }
    if (raw_len < PORT_RES_FRAMEDESC_DISK_SIZE) {
        return PORT_RES_ERR_TRUNCATED;
    }

    uint8_t type = raw[4];
    uint16_t flags = rd_u16_le(raw + 6);
    int16_t w = rd_i16_le(raw + 8);
    int16_t h = rd_i16_le(raw + 10);
    uint16_t row = rd_u16_le(raw + 12);

    if (w <= 0 || h <= 0 || w > RES_MAX_DIM || h > RES_MAX_DIM) {
        return PORT_RES_ERR_BAD_FORMAT;
    }

    size_t pix_bytes = (size_t)w * (size_t)h;
    const uint8_t *data = raw + PORT_RES_FRAMEDESC_DISK_SIZE;
    size_t data_len = raw_len - PORT_RES_FRAMEDESC_DISK_SIZE;

    uint8_t *pixels = (uint8_t *)malloc(pix_bytes);
    if (pixels == NULL) {
        return PORT_RES_ERR_OOM;
    }
    memset(pixels, 0, pix_bytes);

    if (type == RES_BMT_FLAT8) {
        uint16_t src_row = (row >= (uint16_t)w) ? row : (uint16_t)w;
        size_t need = (size_t)src_row * (size_t)h;
        if (data_len < need) {
            free(pixels);
            return PORT_RES_ERR_TRUNCATED;
        }
        for (int y = 0; y < h; y++) {
            memcpy(pixels + (size_t)y * (size_t)w, data + (size_t)y * (size_t)src_row, (size_t)w);
        }
        if (out_scratch_used != NULL) {
            *out_scratch_used = 0u;
        }
    } else if (type == RES_BMT_RSD8) {
        if (scratch == NULL || scratch_cap < pix_bytes) {
            free(pixels);
            return PORT_RES_ERR_OOM;
        }
        size_t unpacked = 0;
        int urc = port_res_rsd8_unpack_safe(data, data_len, scratch, pix_bytes, &unpacked);
        if (urc != PORT_RES_OK) {
            free(pixels);
            return urc;
        }
        memcpy(pixels, scratch, pix_bytes);
        if (out_scratch_used != NULL) {
            *out_scratch_used = pix_bytes;
        }
    } else {
        free(pixels);
        return PORT_RES_ERR_BAD_FORMAT;
    }

    out_bmp->type = RES_BMT_FLAT8;
    out_bmp->flags = flags;
    out_bmp->w = w;
    out_bmp->h = h;
    out_bmp->row = (uint16_t)w;
    out_bmp->anchor.ul_x = rd_i16_le(raw + 16);
    out_bmp->anchor.ul_y = rd_i16_le(raw + 18);
    out_bmp->anchor.lr_x = rd_i16_le(raw + 20);
    out_bmp->anchor.lr_y = rd_i16_le(raw + 22);
    out_bmp->pixels = pixels;
    out_bmp->pixel_bytes = pix_bytes;
    return PORT_RES_OK;
}

int port_res_archive_open(const PortPaths *paths, const char *rel_path, PortResArchive *out_ar) {
    if (paths == NULL || rel_path == NULL || out_ar == NULL) {
        return PORT_RES_ERR_INVALID;
    }
    memset(out_ar, 0, sizeof(*out_ar));

    if (port_file_open(paths, rel_path, PORT_OPEN_READ, &out_ar->file) != PORT_PATH_OK) {
        return PORT_RES_ERR_IO;
    }
    if (port_file_seek(&out_ar->file, 0, SEEK_END) != PORT_PATH_OK ||
        port_file_tell(&out_ar->file, &out_ar->file_size) != PORT_PATH_OK ||
        out_ar->file_size < 128 + 6 ||
        port_file_seek(&out_ar->file, 0, SEEK_SET) != PORT_PATH_OK) {
        port_file_close(&out_ar->file);
        return PORT_RES_ERR_TRUNCATED;
    }

    uint8_t hdr[128];
    size_t got = 0;
    if (port_file_read(&out_ar->file, hdr, sizeof(hdr), &got) != PORT_PATH_OK || got != sizeof(hdr)) {
        port_file_close(&out_ar->file);
        return PORT_RES_ERR_IO;
    }
    static const char sig[16] = {'L', 'G', ' ', 'R', 'e', 's', ' ', 'F', 'i', 'l', 'e', ' ', 'v', '2', 13, 10};
    if (memcmp(hdr, sig, sizeof(sig)) != 0) {
        port_file_close(&out_ar->file);
        return PORT_RES_ERR_BAD_FORMAT;
    }

    int32_t dir_off = rd_i32_le(hdr + 124);
    if (dir_off < 128 || (int64_t)dir_off + 6 > out_ar->file_size) {
        port_file_close(&out_ar->file);
        return PORT_RES_ERR_CORRUPT;
    }

    uint8_t dir_hdr[6];
    if (port_file_seek(&out_ar->file, dir_off, SEEK_SET) != PORT_PATH_OK ||
        port_file_read(&out_ar->file, dir_hdr, sizeof(dir_hdr), &got) != PORT_PATH_OK ||
        got != sizeof(dir_hdr)) {
        port_file_close(&out_ar->file);
        return PORT_RES_ERR_IO;
    }

    uint16_t num_entries = rd_u16_le(dir_hdr);
    int32_t data_off = rd_i32_le(dir_hdr + 2);
    if (num_entries > PORT_RES_MAX_ENTRIES || data_off < 128 ||
        (int64_t)dir_off + 6 + (int64_t)num_entries * 10 > out_ar->file_size) {
        port_file_close(&out_ar->file);
        return PORT_RES_ERR_CORRUPT;
    }

    if (num_entries > 0) {
        out_ar->entries = (PortResEntryMeta *)calloc(num_entries, sizeof(PortResEntryMeta));
        if (out_ar->entries == NULL) {
            port_file_close(&out_ar->file);
            return PORT_RES_ERR_OOM;
        }
        uint32_t cur_off = (uint32_t)data_off;
        for (uint16_t i = 0; i < num_entries; i++) {
            uint8_t raw_ent[10];
            if (port_file_read(&out_ar->file, raw_ent, sizeof(raw_ent), &got) != PORT_PATH_OK ||
                got != sizeof(raw_ent)) {
                port_res_archive_close(out_ar);
                return PORT_RES_ERR_IO;
            }
            uint16_t id = rd_u16_le(raw_ent + 0);
            uint32_t w1 = rd_u32_le(raw_ent + 2);
            uint32_t w2 = rd_u32_le(raw_ent + 6);
            uint32_t sz = w1 & 0x00FFFFFFu;
            uint8_t fl = (uint8_t)(w1 >> 24);
            uint32_t csz = w2 & 0x00FFFFFFu;
            uint8_t tp = (uint8_t)(w2 >> 24);

            if ((int64_t)cur_off + (int64_t)csz > out_ar->file_size) {
                port_res_archive_close(out_ar);
                return PORT_RES_ERR_CORRUPT;
            }
            out_ar->entries[i].id = id;
            out_ar->entries[i].size = sz;
            out_ar->entries[i].flags = fl;
            out_ar->entries[i].csize = csz;
            out_ar->entries[i].type = tp;
            out_ar->entries[i].file_offset = cur_off;
            cur_off = (cur_off + csz + 3u) & ~3u;
        }
    }

    out_ar->num_entries = num_entries;
    out_ar->open = true;
    return PORT_RES_OK;
}

void port_res_archive_close(PortResArchive *ar) {
    if (ar != NULL) {
        port_file_close(&ar->file);
        free(ar->entries);
        memset(ar, 0, sizeof(*ar));
    }
}

const PortResEntryMeta *port_res_archive_find(const PortResArchive *ar, uint16_t id) {
    if (ar == NULL || !ar->open || id == 0u) {
        return NULL;
    }
    for (uint16_t i = 0; i < ar->num_entries; i++) {
        if (ar->entries[i].id == id) {
            return &ar->entries[i];
        }
    }
    return NULL;
}

int port_res_archive_read_raw(PortResArchive *ar, uint16_t id, uint8_t *out_buf, size_t buf_cap,
                              size_t *out_read) {
    const PortResEntryMeta *ent = port_res_archive_find(ar, id);
    if (ent == NULL || out_buf == NULL || out_read == NULL) {
        return PORT_RES_ERR_NOT_FOUND;
    }
    if ((ent->flags & RES_RDF_LZW) != 0u) {
        return PORT_RES_ERR_BAD_FORMAT;
    }
    if (buf_cap < (size_t)ent->csize) {
        return PORT_RES_ERR_OOM;
    }
    if (port_file_seek(&ar->file, (int64_t)ent->file_offset, SEEK_SET) != PORT_PATH_OK) {
        return PORT_RES_ERR_IO;
    }
    size_t got = 0;
    if (port_file_read(&ar->file, out_buf, (size_t)ent->csize, &got) != PORT_PATH_OK ||
        got != (size_t)ent->csize) {
        return PORT_RES_ERR_TRUNCATED;
    }
    *out_read = got;
    return PORT_RES_OK;
}

int port_res_archive_extract_compound_ref(const uint8_t *res_bytes, size_t res_len, uint16_t index,
                                          const uint8_t **out_ptr, size_t *out_len) {
    if (res_bytes == NULL || out_ptr == NULL || out_len == NULL || res_len < 6u) {
        return PORT_RES_ERR_TRUNCATED;
    }
    uint16_t num_refs = rd_u16_le(res_bytes);
    size_t tbl_bytes = 2u + ((size_t)num_refs + 1u) * 4u;
    if (index >= num_refs || res_len < tbl_bytes) {
        return PORT_RES_ERR_NOT_FOUND;
    }
    uint32_t off0 = rd_u32_le(res_bytes + 2u + (size_t)index * 4u);
    uint32_t off1 = rd_u32_le(res_bytes + 2u + ((size_t)index + 1u) * 4u);
    if (off1 < off0 || off1 > res_len) {
        return PORT_RES_ERR_TRUNCATED;
    }
    *out_ptr = res_bytes + off0;
    *out_len = (size_t)(off1 - off0);
    return PORT_RES_OK;
}

int port_res_cache_init(PortResCache *cache, size_t max_cache_bytes, size_t scratch_bytes) {
    if (cache == NULL || max_cache_bytes == 0 || scratch_bytes == 0) {
        return PORT_RES_ERR_INVALID;
    }
    memset(cache, 0, sizeof(*cache));
    cache->scratch = (uint8_t *)malloc(scratch_bytes);
    if (cache->scratch == NULL) {
        return PORT_RES_ERR_OOM;
    }
    cache->max_cache_bytes = max_cache_bytes;
    cache->scratch_cap = scratch_bytes;
    cache->initialized = true;
    return PORT_RES_OK;
}

void port_res_cache_shutdown(PortResCache *cache) {
    if (cache == NULL || !cache->initialized) {
        return;
    }
    for (size_t i = 0; i < PORT_RES_MAX_CACHE_SLOTS; i++) {
        if (cache->slots[i].occupied) {
            free(cache->slots[i].bmp.pixels);
        }
    }
    free(cache->scratch);
    memset(cache, 0, sizeof(*cache));
}

static void free_slot(PortResCache *cache, PortResCacheSlot *slot) {
    if (slot->occupied) {
        cache->used_cache_bytes -= slot->bmp.pixel_bytes;
        free(slot->bmp.pixels);
        memset(slot, 0, sizeof(*slot));
    }
}

static bool evict_one_unlocked(PortResCache *cache) {
    PortResCacheSlot *oldest = NULL;
    for (size_t i = 0; i < PORT_RES_MAX_CACHE_SLOTS; i++) {
        PortResCacheSlot *s = &cache->slots[i];
        if (!s->occupied) {
            continue;
        }
        if (s->lock_count > 0) {
            cache->eviction_skips_pinned++;
            continue;
        }
        if (oldest == NULL || s->last_use_seq < oldest->last_use_seq) {
            oldest = s;
        }
    }
    if (oldest == NULL) {
        return false;
    }
    free_slot(cache, oldest);
    cache->evictions++;
    return true;
}

int port_res_cache_load_framedesc_locked(PortResCache *cache, uint32_t key, const uint8_t *raw,
                                         size_t raw_len, const PortResBitmap **out_bmp) {
    if (cache == NULL || !cache->initialized || out_bmp == NULL) {
        return PORT_RES_ERR_INVALID;
    }

    for (size_t i = 0; i < PORT_RES_MAX_CACHE_SLOTS; i++) {
        if (cache->slots[i].occupied && cache->slots[i].key == key) {
            if (cache->slots[i].lock_count == 0) {
                cache->locks_active++;
            }
            cache->slots[i].lock_count++;
            cache->slots[i].last_use_seq = ++cache->use_seq;
            *out_bmp = &cache->slots[i].bmp;
            return PORT_RES_OK;
        }
    }

    PortResBitmap decoded;
    memset(&decoded, 0, sizeof(decoded));
    size_t scratch_used = 0;
    int drc = port_res_decode_framedesc(raw, raw_len, cache->scratch, cache->scratch_cap, &scratch_used, &decoded);
    if (drc != PORT_RES_OK) {
        return drc;
    }
    if (scratch_used > cache->peak_scratch_bytes) {
        cache->peak_scratch_bytes = scratch_used;
    }
    cache->decode_bytes_total += decoded.pixel_bytes;

    if (decoded.pixel_bytes > cache->max_cache_bytes) {
        free(decoded.pixels);
        return PORT_RES_ERR_CACHE_FULL;
    }

    while (cache->used_cache_bytes + decoded.pixel_bytes > cache->max_cache_bytes) {
        if (!evict_one_unlocked(cache)) {
            free(decoded.pixels);
            return PORT_RES_ERR_CACHE_FULL;
        }
    }

    PortResCacheSlot *empty = NULL;
    for (size_t i = 0; i < PORT_RES_MAX_CACHE_SLOTS; i++) {
        if (!cache->slots[i].occupied) {
            empty = &cache->slots[i];
            break;
        }
    }
    if (empty == NULL) {
        if (!evict_one_unlocked(cache)) {
            free(decoded.pixels);
            return PORT_RES_ERR_CACHE_FULL;
        }
        for (size_t i = 0; i < PORT_RES_MAX_CACHE_SLOTS; i++) {
            if (!cache->slots[i].occupied) {
                empty = &cache->slots[i];
                break;
            }
        }
    }
    if (empty == NULL) {
        free(decoded.pixels);
        return PORT_RES_ERR_CACHE_FULL;
    }

    empty->occupied = true;
    empty->key = key;
    empty->lock_count = 1u;
    empty->last_use_seq = ++cache->use_seq;
    empty->bmp = decoded;
    cache->used_cache_bytes += decoded.pixel_bytes;
    if (cache->used_cache_bytes > cache->peak_cache_bytes) {
        cache->peak_cache_bytes = cache->used_cache_bytes;
    }
    cache->locks_active++;
    *out_bmp = &empty->bmp;
    return PORT_RES_OK;
}

int port_res_cache_unlock(PortResCache *cache, uint32_t key) {
    if (cache == NULL || !cache->initialized) {
        return PORT_RES_ERR_INVALID;
    }
    for (size_t i = 0; i < PORT_RES_MAX_CACHE_SLOTS; i++) {
        if (cache->slots[i].occupied && cache->slots[i].key == key) {
            if (cache->slots[i].lock_count > 0) {
                cache->slots[i].lock_count--;
                if (cache->slots[i].lock_count == 0 && cache->locks_active > 0) {
                    cache->locks_active--;
                }
            }
            return PORT_RES_OK;
        }
    }
    return PORT_RES_ERR_NOT_FOUND;
}

size_t port_res_cache_release_unlocked(PortResCache *cache) {
    if (cache == NULL || !cache->initialized) {
        return 0u;
    }
    size_t freed = 0u;
    for (size_t i = 0; i < PORT_RES_MAX_CACHE_SLOTS; i++) {
        if (cache->slots[i].occupied && cache->slots[i].lock_count == 0u) {
            free_slot(cache, &cache->slots[i]);
            freed++;
        }
    }
    return freed;
}

// --- Self-test: raw + RSD8 (unaligned input), truncated stream, cache pin/evict, synthetic .RES via PortPaths ---

static void wr_u16_le(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void wr_u32_le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static void build_framedesc_header(uint8_t *dst, uint8_t type, int16_t w, int16_t h,
                                   int16_t ulx, int16_t uly, int16_t lrx, int16_t lry) {
    memset(dst, 0, PORT_RES_FRAMEDESC_DISK_SIZE);
    dst[4] = type;
    wr_u16_le(dst + 8, (uint16_t)w);
    wr_u16_le(dst + 10, (uint16_t)h);
    wr_u16_le(dst + 12, (uint16_t)w);
    wr_u16_le(dst + 16, (uint16_t)ulx);
    wr_u16_le(dst + 18, (uint16_t)uly);
    wr_u16_le(dst + 20, (uint16_t)lrx);
    wr_u16_le(dst + 22, (uint16_t)lry);
}

static int ensure_dir(const char *path) {
    struct stat st;
    if (stat(path, &st) == 0) {
        return S_ISDIR(st.st_mode) ? 0 : -1;
    }
#ifdef _WIN32
    return -1;
#else
    return mkdir(path, 0755);
#endif
}

int port_res_run_self_test(const char *scratch_dir, char *out_buf, size_t out_cap) {
    if (scratch_dir == NULL || out_buf == NULL || out_cap == 0) {
        return -1;
    }

    // 1. Build raw 16x8 bitmap fixture + odd-offset (+1) RSD8 16x8 fixture
    uint8_t raw_fd[PORT_RES_FRAMEDESC_DISK_SIZE + 128];
    build_framedesc_header(raw_fd, RES_BMT_FLAT8, 16, 8, 2, 3, 14, 7);
    for (size_t i = 0; i < 128u; i++) {
        raw_fd[PORT_RES_FRAMEDESC_DISK_SIZE + i] = (uint8_t)((i * 7u + 1u) & 0xFFu);
    }

    // RSD8: run(16, 0xAA), dump(4, 1..4), skip(12), long_run(96, 0x55), end(0x80,0,0) = 128 bytes
    uint8_t rsd_buf_unaligned[1 + PORT_RES_FRAMEDESC_DISK_SIZE + 16];
    uint8_t *rsd_fd = rsd_buf_unaligned + 1; // force odd address (+1)
    build_framedesc_header(rsd_fd, RES_BMT_RSD8, 16, 8, 1, 1, 15, 6);
    size_t rp = PORT_RES_FRAMEDESC_DISK_SIZE;
    rsd_fd[rp++] = 0x00u; rsd_fd[rp++] = 16u; rsd_fd[rp++] = 0xAAu;
    rsd_fd[rp++] = 4u; rsd_fd[rp++] = 1u; rsd_fd[rp++] = 2u; rsd_fd[rp++] = 3u; rsd_fd[rp++] = 4u;
    rsd_fd[rp++] = (uint8_t)(0x80u | 12u);
    rsd_fd[rp++] = 0x80u; wr_u16_le(rsd_fd + rp, (uint16_t)(0xC000u | 96u)); rp += 2u; rsd_fd[rp++] = 0x55u;
    rsd_fd[rp++] = 0x80u; rsd_fd[rp++] = 0x00u; rsd_fd[rp++] = 0x00u;
    size_t rsd_len = rp;

    // 2. Write synthetic .RES file into scratch_dir/res/DaTa/TeSt_GfX.ReS and load via PortPaths
    char res_dir[PORT_PATH_MAX];
    char data_dir[PORT_PATH_MAX + 32];
    char save_dir[PORT_PATH_MAX];
    char res_path[PORT_PATH_MAX + 64];
    if (snprintf(res_dir, sizeof(res_dir), "%s/res", scratch_dir) >= (int)sizeof(res_dir) ||
        snprintf(data_dir, sizeof(data_dir), "%s/DaTa", res_dir) >= (int)sizeof(data_dir) ||
        snprintf(save_dir, sizeof(save_dir), "%s/save", scratch_dir) >= (int)sizeof(save_dir) ||
        snprintf(res_path, sizeof(res_path), "%s/TeSt_GfX.ReS", data_dir) >= (int)sizeof(res_path)) {
        snprintf(out_buf, out_cap, "RES_ERR: scratch path too long\n");
        return -2;
    }
    if (ensure_dir(scratch_dir) != 0 || ensure_dir(res_dir) != 0 || ensure_dir(data_dir) != 0 ||
        ensure_dir(save_dir) != 0) {
        snprintf(out_buf, out_cap, "RES_ERR: mkdir failed\n");
        return -2;
    }

    uint32_t data_off = 128u;
    uint32_t aligned_rsd = (uint32_t)((rsd_len + 3u) & ~3u);
    uint32_t dir_off = data_off + aligned_rsd;
    uint8_t file_buf[512];
    memset(file_buf, 0, sizeof(file_buf));
    memcpy(file_buf, "LG Res File v2\r\n", 16);
    wr_u32_le(file_buf + 124, dir_off);
    memcpy(file_buf + data_off, rsd_fd, rsd_len);
    wr_u16_le(file_buf + dir_off, 1u); // numEntries = 1
    wr_u32_le(file_buf + dir_off + 2, data_off);
    wr_u16_le(file_buf + dir_off + 6, 400u); // entry id = 400
    wr_u32_le(file_buf + dir_off + 8, (uint32_t)rsd_len);
    wr_u32_le(file_buf + dir_off + 12, (uint32_t)rsd_len);
    FILE *fp = fopen(res_path, "wb");
    if (fp == NULL) {
        snprintf(out_buf, out_cap, "RES_ERR: create res failed\n");
        return -3;
    }
    fwrite(file_buf, 1, dir_off + 16u, fp);
    fclose(fp);

    PortPaths paths;
    PortPathsConfig pcfg = {res_dir, save_dir, false};
    PortResArchive ar;
    uint8_t read_raw[256];
    size_t read_len = 0;
    if (port_paths_init(&paths, &pcfg) != PORT_PATH_OK ||
        port_res_archive_open(&paths, "test_gfx.res", &ar) != PORT_RES_OK ||
        port_res_archive_read_raw(&ar, 400u, read_raw, sizeof(read_raw), &read_len) != PORT_RES_OK) {
        port_res_archive_close(&ar);
        port_paths_shutdown(&paths);
        snprintf(out_buf, out_cap, "RES_ERR: archive open/read failed\n");
        return -4;
    }
    port_res_archive_close(&ar);
    port_paths_shutdown(&paths);
    remove(res_path);
    rmdir(data_dir);
    rmdir(res_dir);
    rmdir(save_dir);

    // 3. Bounded cache test (cap=256 bytes: fits 2x128-byte bitmaps, 3rd forces eviction without freeing pinned)
    PortResCache cache;
    if (port_res_cache_init(&cache, 256u, 4096u) != PORT_RES_OK) {
        snprintf(out_buf, out_cap, "RES_ERR: cache init failed\n");
        return -5;
    }

    const PortResBitmap *bmp_raw = NULL;
    const PortResBitmap *bmp_rsd = NULL;
    const PortResBitmap *bmp_evict = NULL;
    if (port_res_cache_load_framedesc_locked(&cache, 100u, raw_fd, sizeof(raw_fd), &bmp_raw) != PORT_RES_OK ||
        port_res_cache_load_framedesc_locked(&cache, 200u, read_raw, read_len, &bmp_rsd) != PORT_RES_OK) {
        port_res_cache_shutdown(&cache);
        snprintf(out_buf, out_cap, "RES_ERR: load raw/rsd failed\n");
        return -6;
    }
    uint32_t raw_crc = port_frame_crc32(bmp_raw->pixels, bmp_raw->pixel_bytes);
    uint32_t rsd_crc = port_frame_crc32(bmp_rsd->pixels, bmp_rsd->pixel_bytes);
    PortResAnchor raw_anc = bmp_raw->anchor;
    PortResAnchor rsd_anc = bmp_rsd->anchor;

    // Unlock 200 (keep 100 pinned!), load 300 -> must evict 200, keep 100 pinned
    port_res_cache_unlock(&cache, 200u);
    if (port_res_cache_load_framedesc_locked(&cache, 300u, raw_fd, sizeof(raw_fd), &bmp_evict) != PORT_RES_OK) {
        port_res_cache_shutdown(&cache);
        snprintf(out_buf, out_cap, "RES_ERR: eviction load failed\n");
        return -7;
    }
    // Load 400 while BOTH 100 and 300 are pinned (256/256 used) -> MUST refuse to free pinned data!
    const PortResBitmap *bmp_fail = NULL;
    int rc_pinned_full = port_res_cache_load_framedesc_locked(&cache, 400u, raw_fd, sizeof(raw_fd), &bmp_fail);

    // Truncated stream rejection
    const PortResBitmap *bmp_trunc = NULL;
    int rc_trunc = port_res_cache_load_framedesc_locked(&cache, 500u, read_raw, read_len - 4u, &bmp_trunc);

    // Unlock 300, release between levels -> frees 300, keeps pinned 100
    port_res_cache_unlock(&cache, 300u);
    size_t rel1 = port_res_cache_release_unlocked(&cache);
    size_t used_after_lvl = cache.used_cache_bytes;
    port_res_cache_unlock(&cache, 100u);
    size_t rel2 = port_res_cache_release_unlocked(&cache);
    size_t used_final = cache.used_cache_bytes;

    uint32_t evicts = cache.evictions;
    uint32_t skips = cache.eviction_skips_pinned;
    size_t scratch_pk = cache.peak_scratch_bytes;
    port_res_cache_shutdown(&cache);

    if (rc_pinned_full != PORT_RES_ERR_CACHE_FULL || rc_trunc != PORT_RES_ERR_TRUNCATED ||
        rel1 != 1u || used_after_lvl != 128u || rel2 != 1u || used_final != 0u || evicts != 1u || skips < 1u) {
        snprintf(out_buf, out_cap,
                 "RES_ERR: full=%d trunc=%d rel=(%zu,%zu) used=(%zu,%zu) ev=%u sk=%u\n",
                 rc_pinned_full, rc_trunc, rel1, rel2, used_after_lvl, used_final,
                 (unsigned)evicts, (unsigned)skips);
        return -8;
    }

    int written = snprintf(
        out_buf, out_cap,
        "RES_RAW: crc=0x%08x anc=(%d,%d,%d,%d)\n"
        "RES_RSD8: crc=0x%08x anc=(%d,%d,%d,%d) scratch=%zu\n"
        "RES_CACHE: full=%d trunc=%d evict=%u skips=%u rel=(%zu,%zu)\n",
        (unsigned)raw_crc, (int)raw_anc.ul_x, (int)raw_anc.ul_y, (int)raw_anc.lr_x, (int)raw_anc.lr_y,
        (unsigned)rsd_crc, (int)rsd_anc.ul_x, (int)rsd_anc.ul_y, (int)rsd_anc.lr_x, (int)rsd_anc.lr_y,
        scratch_pk, rc_pinned_full, rc_trunc, (unsigned)evicts, (unsigned)skips, rel1, rel2);
    if (written < 0 || (size_t)written >= out_cap) {
        return -9;
    }
    return 0;
}

#ifdef SHOCKOLATE_RES_HOST_MAIN
int main(int argc, char **argv) {
    const char *scratch = (argc > 1) ? argv[1] : ".port/tmp/M12_host_scratch";
    char buf[512];
    int rc = port_res_run_self_test(scratch, buf, sizeof(buf));
    if (rc != 0) {
        fprintf(stderr, "RES_TEST: FAIL (%d)\n%s", rc, buf);
        return 1;
    }
    printf("%sRES_TEST: PASS (0)\n", buf);
    return 0;
}
#endif
