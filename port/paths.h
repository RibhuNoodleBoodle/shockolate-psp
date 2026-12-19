#ifndef SHOCKOLATE_PORT_PATHS_H
#define SHOCKOLATE_PORT_PATHS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_PATH_MAX 256
#define PORT_COMPONENT_MAX 64
#define PORT_MAX_COMPONENTS 8

typedef enum PortPathStatus {
    PORT_PATH_OK = 0,
    PORT_PATH_ERR_INVALID = -1,
    PORT_PATH_ERR_TOO_LONG = -2,
    PORT_PATH_ERR_TRAVERSAL = -3,
    PORT_PATH_ERR_NOT_FOUND = -4,
    PORT_PATH_ERR_DUPLICATE_CASE = -5,
    PORT_PATH_ERR_READ_ONLY = -6,
    PORT_PATH_ERR_IO = -7
} PortPathStatus;

typedef enum PortOpenMode {
    PORT_OPEN_READ = 0,
    PORT_OPEN_WRITE = 1,
    PORT_OPEN_READ_WRITE = 2
} PortOpenMode;

typedef struct PortPathsConfig {
    const char *read_root;
    const char *write_root;
    bool write_read_only;
} PortPathsConfig;

typedef struct PortPaths {
    bool initialized;
    bool write_read_only;
    char read_root[PORT_PATH_MAX];
    char data_dir[PORT_PATH_MAX];
    char write_root[PORT_PATH_MAX];
} PortPaths;

typedef struct PortFile {
    FILE *fp;
    PortOpenMode mode;
    bool is_open;
} PortFile;

int port_paths_init(PortPaths *paths, const PortPathsConfig *cfg);
void port_paths_shutdown(PortPaths *paths);

int port_paths_match_entries(const char *const *entries, size_t entry_count, const char *target, char *out_match,
                             size_t out_cap);

int port_paths_resolve_read(const PortPaths *paths, const char *rel_path, char *out_path, size_t out_cap);
int port_paths_resolve_write(const PortPaths *paths, const char *rel_path, char *out_path, size_t out_cap);

int port_file_open(const PortPaths *paths, const char *rel_path, PortOpenMode mode, PortFile *out_file);
int port_file_read(PortFile *file, void *buf, size_t size, size_t *out_read);
int port_file_write(PortFile *file, const void *buf, size_t size, size_t *out_written);
int port_file_seek(PortFile *file, int64_t offset, int whence);
int port_file_tell(PortFile *file, int64_t *out_pos);
void port_file_close(PortFile *file);

int port_paths_run_self_test(const char *scratch_dir, char *out_buf, size_t out_cap);

#ifdef __cplusplus
}
#endif

#endif // SHOCKOLATE_PORT_PATHS_H
