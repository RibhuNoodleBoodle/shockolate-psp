#ifndef SHOCKOLATE_PORT_WORLD_H
#define SHOCKOLATE_PORT_WORLD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "port/paths.h"
#include "port/resources.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum PortWorldStatus {
    PORT_WORLD_OK = 0,
    PORT_WORLD_ERR_INVALID = -1,
    PORT_WORLD_ERR_IO = -2,
    PORT_WORLD_ERR_BAD_FORMAT = -3,
    PORT_WORLD_ERR_TRUNCATED = -4,
    PORT_WORLD_ERR_CORRUPT = -5,
    PORT_WORLD_ERR_OOM = -6,
    PORT_WORLD_ERR_VALIDATION = -7
} PortWorldStatus;

typedef struct PortWorldSummary {
    int level_num;
    uint32_t map_version;
    uint32_t object_version;
    uint32_t x_size;
    uint32_t y_size;
    uint32_t x_shft;
    uint32_t y_shft;
    uint32_t z_shft;
    uint8_t cyber;
    uint32_t active_objects;
    uint32_t active_objrefs;
    uint32_t open_tiles;
    uint32_t solid_tiles;
    uint32_t map_crc32;
    uint32_t objs_crc32;
    uint32_t scene_crc32;
    int16_t cam_tile_x;
    int16_t cam_tile_y;
    uint16_t loved_tex_0;
    uint16_t loved_tex_1;
} PortWorldSummary;

typedef struct PortWorld {
    bool open;
    PortResArchive archive;
    bool level_loaded;
    int loaded_level;
    uint8_t *lzw_work;
    PortWorldSummary summary;
} PortWorld;

int port_world_lzw_expand_safe(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap,
                               uint8_t *lzw_work, size_t *out_written);

int port_world_open(PortWorld *world, const PortPaths *paths, const char *archive_rel_path);
void port_world_close(PortWorld *world);

int port_world_load_level(PortWorld *world, int level_num);
void port_world_dispose_level(PortWorld *world);

int port_world_decode_player_from_file(const PortPaths *paths, const char *save_rel_path,
                                       uint16_t res_id, int *out_layout_kind,
                                       uint8_t *out_level, uint16_t *out_rep);

int port_world_run_self_test(const char *read_root, const char *write_root,
                             bool present_on_ge, char *out_buf, size_t out_cap);

#ifdef __cplusplus
}
#endif

#endif // SHOCKOLATE_PORT_WORLD_H
