#ifndef SHOCKOLATE_PORT_STORAGE_H
#define SHOCKOLATE_PORT_STORAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "port/paths.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_STORAGE_OK 0
#define PORT_STORAGE_ERR_INVALID -1
#define PORT_STORAGE_ERR_IO -2
#define PORT_STORAGE_ERR_FULL_DISK -3
#define PORT_STORAGE_ERR_VERIFY -4
#define PORT_STORAGE_ERR_BAD_FORMAT -5
#define PORT_STORAGE_ERR_NO_BACKUP -6

typedef enum PortStorageFault {
    PORT_STORAGE_FAULT_NONE = 0,
    PORT_STORAGE_FAULT_FULL_DISK = 1,
    PORT_STORAGE_FAULT_INTERRUPTED = 2
} PortStorageFault;

typedef struct PortPrefs {
    uint8_t language;
    bool capture_mouse;
    bool invert_mouse_y;
    uint8_t music_vol;
    uint8_t sfx_vol;
    uint8_t alog_vol;
    uint8_t detail;
} PortPrefs;

typedef struct PortSaveSnapshot {
    char comment[32];
    char player_name[20];
    uint8_t level;
    uint16_t rep;
    uint8_t hit_points;
    uint32_t game_time;
    uint8_t weapon_type0;
    uint8_t weapon_ammo0;
    uint8_t hardware_lantern;
    uint8_t questvar_4;
    uint8_t questbit_mask0;
    uint32_t map_x_size;
    uint32_t map_y_size;
    uint32_t map_tile_crc;
    int layout_kind; // 32 (legacy M32) or 64 (enhanced M64)
} PortSaveSnapshot;

int port_storage_write_atomic(const PortPaths *paths, const char *rel_name, const uint8_t *data,
                              size_t len, PortStorageFault fault, bool keep_backup);
int port_storage_recover_backup(const PortPaths *paths, const char *rel_name);

int port_storage_save_prefs(const PortPaths *paths, const PortPrefs *prefs,
                            PortStorageFault fault);
int port_storage_load_prefs(const PortPaths *paths, PortPrefs *out_prefs);

int port_storage_save_game(const PortPaths *paths, const char *rel_archive,
                           const PortSaveSnapshot *snap, bool enhanced_m64,
                           PortStorageFault fault);
int port_storage_load_game(const PortPaths *paths, const char *rel_archive,
                           PortSaveSnapshot *out_snap);

int port_storage_run_self_test(const char *read_root, const char *write_root, char *out_buf,
                               size_t out_cap);

#ifdef __cplusplus
}
#endif

#endif // SHOCKOLATE_PORT_STORAGE_H
