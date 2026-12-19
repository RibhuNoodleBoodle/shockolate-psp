#ifndef SHOCKOLATE_PORT_RESOURCES_H
#define SHOCKOLATE_PORT_RESOURCES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "port/paths.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_RES_MAX_ENTRIES 1024u
#define PORT_RES_MAX_CACHE_SLOTS 64u
#define PORT_RES_DEFAULT_CACHE_BYTES (512u * 1024u)
#define PORT_RES_DEFAULT_SCRATCH_BYTES (128u * 1024u)
#define PORT_RES_FRAMEDESC_DISK_SIZE 28u

typedef enum PortResStatus {
    PORT_RES_OK = 0,
    PORT_RES_ERR_INVALID = -1,
    PORT_RES_ERR_IO = -2,
    PORT_RES_ERR_BAD_FORMAT = -3,
    PORT_RES_ERR_TRUNCATED = -4,
    PORT_RES_ERR_CORRUPT = -5,
    PORT_RES_ERR_NOT_FOUND = -6,
    PORT_RES_ERR_CACHE_FULL = -7,
    PORT_RES_ERR_OOM = -8
} PortResStatus;

typedef struct PortResAnchor {
    int16_t ul_x;
    int16_t ul_y;
    int16_t lr_x;
    int16_t lr_y;
} PortResAnchor;

typedef struct PortResBitmap {
    uint8_t type;
    uint16_t flags;
    int16_t w;
    int16_t h;
    uint16_t row;
    PortResAnchor anchor;
    uint8_t *pixels;
    size_t pixel_bytes;
} PortResBitmap;

typedef struct PortResEntryMeta {
    uint16_t id;
    uint32_t size;
    uint8_t flags;
    uint32_t csize;
    uint8_t type;
    uint32_t file_offset;
} PortResEntryMeta;

typedef struct PortResArchive {
    bool open;
    PortFile file;
    int64_t file_size;
    uint16_t num_entries;
    PortResEntryMeta *entries;
} PortResArchive;

typedef struct PortResCacheSlot {
    bool occupied;
    uint32_t key;
    uint32_t lock_count;
    uint64_t last_use_seq;
    PortResBitmap bmp;
} PortResCacheSlot;

typedef struct PortResCache {
    bool initialized;
    size_t max_cache_bytes;
    size_t used_cache_bytes;
    size_t peak_cache_bytes;
    size_t scratch_cap;
    size_t peak_scratch_bytes;
    uint8_t *scratch;

    uint64_t use_seq;
    uint32_t locks_active;
    uint32_t evictions;
    uint32_t eviction_skips_pinned;
    size_t decode_bytes_total;

    PortResCacheSlot slots[PORT_RES_MAX_CACHE_SLOTS];
} PortResCache;

int port_res_rsd8_unpack_safe(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap,
                              size_t *out_written);
int port_res_decode_framedesc(const uint8_t *raw, size_t raw_len, uint8_t *scratch, size_t scratch_cap,
                              size_t *out_scratch_used, PortResBitmap *out_bmp);

int port_res_archive_open(const PortPaths *paths, const char *rel_path, PortResArchive *out_ar);
void port_res_archive_close(PortResArchive *ar);
const PortResEntryMeta *port_res_archive_find(const PortResArchive *ar, uint16_t id);
int port_res_archive_read_raw(PortResArchive *ar, uint16_t id, uint8_t *out_buf, size_t buf_cap,
                              size_t *out_read);
int port_res_archive_extract_compound_ref(const uint8_t *res_bytes, size_t res_len, uint16_t index,
                                          const uint8_t **out_ptr, size_t *out_len);

int port_res_cache_init(PortResCache *cache, size_t max_cache_bytes, size_t scratch_bytes);
void port_res_cache_shutdown(PortResCache *cache);
int port_res_cache_load_framedesc_locked(PortResCache *cache, uint32_t key, const uint8_t *raw,
                                         size_t raw_len, const PortResBitmap **out_bmp);
int port_res_cache_unlock(PortResCache *cache, uint32_t key);
size_t port_res_cache_release_unlocked(PortResCache *cache);

int port_res_run_self_test(const char *scratch_dir, char *out_buf, size_t out_cap);

#ifdef __cplusplus
}
#endif

#endif // SHOCKOLATE_PORT_RESOURCES_H
