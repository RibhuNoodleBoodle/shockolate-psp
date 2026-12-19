#include "port/paths.h"

#include <ctype.h>
#include <dirent.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int ci_equals(const char *a, const char *b) {
    if (a == NULL || b == NULL) {
        return 0;
    }
    while (*a != '\0' && *b != '\0') {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return 0;
        }
        a++;
        b++;
    }
    return (*a == '\0' && *b == '\0');
}

static int copy_bounded(char *dst, size_t dst_cap, const char *src) {
    if (dst == NULL || dst_cap == 0 || src == NULL) {
        return PORT_PATH_ERR_INVALID;
    }
    size_t len = strlen(src);
    if (len >= dst_cap) {
        return PORT_PATH_ERR_TOO_LONG;
    }
    memcpy(dst, src, len + 1);
    return PORT_PATH_OK;
}

static void strip_trailing_slashes(char *path) {
    size_t len = strlen(path);
    while (len > 1 && path[len - 1] == '/') {
        if (len == 2 && path[0] == '/') {
            break;
        }
        // Preserve "ms0:/" drive root slash
        if (len >= 2 && path[len - 2] == ':') {
            break;
        }
        path[--len] = '\0';
    }
}

static int join_bounded(char *dst, size_t dst_cap, const char *base, const char *elem) {
    if (dst == NULL || base == NULL || elem == NULL) {
        return PORT_PATH_ERR_INVALID;
    }
    size_t blen = strlen(base);
    size_t elen = strlen(elem);
    int need_slash = (blen > 0 && base[blen - 1] != '/') ? 1 : 0;
    if (blen + (size_t)need_slash + elen >= dst_cap) {
        return PORT_PATH_ERR_TOO_LONG;
    }
    if (dst != base) {
        memcpy(dst, base, blen);
    }
    size_t pos = blen;
    if (need_slash) {
        dst[pos++] = '/';
    }
    memcpy(dst + pos, elem, elen);
    dst[pos + elen] = '\0';
    return PORT_PATH_OK;
}

static int validate_and_split_rel(const char *rel_path, char parts[PORT_MAX_COMPONENTS][PORT_COMPONENT_MAX],
                                  size_t *out_count) {
    if (rel_path == NULL || out_count == NULL || rel_path[0] == '\0') {
        return PORT_PATH_ERR_INVALID;
    }
    if (rel_path[0] == '/' || rel_path[0] == '\\') {
        return PORT_PATH_ERR_TRAVERSAL;
    }

    size_t count = 0;
    const char *p = rel_path;
    while (*p != '\0') {
        if (count >= PORT_MAX_COMPONENTS) {
            return PORT_PATH_ERR_TOO_LONG;
        }
        const char *seg_start = p;
        size_t seg_len = 0;
        while (*p != '\0' && *p != '/') {
            if (*p == '\\' || *p == ':') {
                return PORT_PATH_ERR_TRAVERSAL;
            }
            seg_len++;
            p++;
        }
        if (seg_len == 0) {
            return PORT_PATH_ERR_INVALID;
        }
        if (seg_len >= PORT_COMPONENT_MAX) {
            return PORT_PATH_ERR_TOO_LONG;
        }
        if ((seg_len == 1 && seg_start[0] == '.') ||
            (seg_len == 2 && seg_start[0] == '.' && seg_start[1] == '.')) {
            return PORT_PATH_ERR_TRAVERSAL;
        }
        memcpy(parts[count], seg_start, seg_len);
        parts[count][seg_len] = '\0';
        count++;
        if (*p == '/') {
            p++;
            if (*p == '\0') {
                return PORT_PATH_ERR_INVALID;
            }
        }
    }

    if (count == 0) {
        return PORT_PATH_ERR_INVALID;
    }
    *out_count = count;
    return PORT_PATH_OK;
}

static int has_traversal_text(const char *root) {
    if (root == NULL || root[0] == '\0') {
        return 1;
    }
    if (strchr(root, '\\') != NULL) {
        return 1;
    }
    const char *p = root;
    while (*p != '\0') {
        if (p[0] == '.' && p[1] == '.' &&
            (p == root || p[-1] == '/') &&
            (p[2] == '\0' || p[2] == '/')) {
            return 1;
        }
        p++;
    }
    return 0;
}

int port_paths_match_entries(const char *const *entries, size_t entry_count, const char *target, char *out_match,
                             size_t out_cap) {
    if (entries == NULL || target == NULL || out_match == NULL || out_cap == 0) {
        return PORT_PATH_ERR_INVALID;
    }
    size_t matches = 0;
    const char *matched_name = NULL;
    for (size_t i = 0; i < entry_count; i++) {
        if (entries[i] != NULL && ci_equals(entries[i], target)) {
            matches++;
            if (matches == 1) {
                matched_name = entries[i];
            } else {
                return PORT_PATH_ERR_DUPLICATE_CASE;
            }
        }
    }
    if (matches == 0 || matched_name == NULL) {
        return PORT_PATH_ERR_NOT_FOUND;
    }
    return copy_bounded(out_match, out_cap, matched_name);
}

static int find_ci_entry_in_dir(const char *dir_path, const char *target, bool want_dir, char *out_name,
                                size_t out_cap) {
    if (dir_path == NULL || target == NULL || out_name == NULL || out_cap == 0) {
        return PORT_PATH_ERR_INVALID;
    }

    DIR *dp = opendir(dir_path);
    if (dp == NULL) {
        return PORT_PATH_ERR_NOT_FOUND;
    }

    size_t matches = 0;
    char candidate[PORT_COMPONENT_MAX];
    candidate[0] = '\0';

    struct dirent *ent;
    while ((ent = readdir(dp)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
            continue;
        }
        if (ci_equals(ent->d_name, target)) {
            matches++;
            if (matches > 1) {
                closedir(dp);
                return PORT_PATH_ERR_DUPLICATE_CASE;
            }
            if (strlen(ent->d_name) >= sizeof(candidate)) {
                closedir(dp);
                return PORT_PATH_ERR_TOO_LONG;
            }
            strcpy(candidate, ent->d_name);
        }
    }
    closedir(dp);

    if (matches == 0) {
        return PORT_PATH_ERR_NOT_FOUND;
    }

    char full[PORT_PATH_MAX];
    int rc = join_bounded(full, sizeof(full), dir_path, candidate);
    if (rc != PORT_PATH_OK) {
        return rc;
    }
    struct stat st;
    if (stat(full, &st) != 0) {
        return PORT_PATH_ERR_NOT_FOUND;
    }
    bool is_dir = S_ISDIR(st.st_mode);
    if (want_dir != is_dir) {
        return PORT_PATH_ERR_NOT_FOUND;
    }
    return copy_bounded(out_name, out_cap, candidate);
}

int port_paths_init(PortPaths *paths, const PortPathsConfig *cfg) {
    if (paths == NULL || cfg == NULL) {
        return PORT_PATH_ERR_INVALID;
    }
    memset(paths, 0, sizeof(*paths));

    if (has_traversal_text(cfg->read_root) || has_traversal_text(cfg->write_root)) {
        return PORT_PATH_ERR_TRAVERSAL;
    }

    int rc = copy_bounded(paths->read_root, sizeof(paths->read_root), cfg->read_root);
    if (rc != PORT_PATH_OK) {
        memset(paths, 0, sizeof(*paths));
        return rc;
    }
    strip_trailing_slashes(paths->read_root);

    rc = copy_bounded(paths->write_root, sizeof(paths->write_root), cfg->write_root);
    if (rc != PORT_PATH_OK) {
        memset(paths, 0, sizeof(*paths));
        return rc;
    }
    strip_trailing_slashes(paths->write_root);

    // Resolve res/data directory case once at initialization.
    char data_elem[PORT_COMPONENT_MAX];
    rc = find_ci_entry_in_dir(paths->read_root, "data", true, data_elem, sizeof(data_elem));
    if (rc != PORT_PATH_OK) {
        memset(paths, 0, sizeof(*paths));
        return rc;
    }
    rc = join_bounded(paths->data_dir, sizeof(paths->data_dir), paths->read_root, data_elem);
    if (rc != PORT_PATH_OK) {
        memset(paths, 0, sizeof(*paths));
        return rc;
    }

    paths->write_read_only = cfg->write_read_only;
    paths->initialized = true;
    return PORT_PATH_OK;
}

void port_paths_shutdown(PortPaths *paths) {
    if (paths != NULL) {
        memset(paths, 0, sizeof(*paths));
    }
}

int port_paths_resolve_read(const PortPaths *paths, const char *rel_path, char *out_path, size_t out_cap) {
    if (paths == NULL || !paths->initialized || out_path == NULL || out_cap == 0) {
        return PORT_PATH_ERR_INVALID;
    }

    char parts[PORT_MAX_COMPONENTS][PORT_COMPONENT_MAX];
    size_t count = 0;
    int rc = validate_and_split_rel(rel_path, parts, &count);
    if (rc != PORT_PATH_OK) {
        return rc;
    }

    char cur[PORT_PATH_MAX];
    rc = copy_bounded(cur, sizeof(cur), paths->data_dir);
    if (rc != PORT_PATH_OK) {
        return rc;
    }

    for (size_t i = 0; i < count; i++) {
        bool want_dir = (i + 1 < count);
        char matched[PORT_COMPONENT_MAX];
        rc = find_ci_entry_in_dir(cur, parts[i], want_dir, matched, sizeof(matched));
        if (rc != PORT_PATH_OK) {
            return rc;
        }
        rc = join_bounded(cur, sizeof(cur), cur, matched);
        if (rc != PORT_PATH_OK) {
            return rc;
        }
    }

    return copy_bounded(out_path, out_cap, cur);
}

int port_paths_resolve_write(const PortPaths *paths, const char *rel_path, char *out_path, size_t out_cap) {
    if (paths == NULL || !paths->initialized || out_path == NULL || out_cap == 0) {
        return PORT_PATH_ERR_INVALID;
    }
    if (paths->write_read_only) {
        return PORT_PATH_ERR_READ_ONLY;
    }

    char parts[PORT_MAX_COMPONENTS][PORT_COMPONENT_MAX];
    size_t count = 0;
    int rc = validate_and_split_rel(rel_path, parts, &count);
    if (rc != PORT_PATH_OK) {
        return rc;
    }

    char cur[PORT_PATH_MAX];
    rc = copy_bounded(cur, sizeof(cur), paths->write_root);
    if (rc != PORT_PATH_OK) {
        return rc;
    }

    for (size_t i = 0; i < count; i++) {
        rc = join_bounded(cur, sizeof(cur), cur, parts[i]);
        if (rc != PORT_PATH_OK) {
            return rc;
        }
    }
    return copy_bounded(out_path, out_cap, cur);
}

int port_file_open(const PortPaths *paths, const char *rel_path, PortOpenMode mode, PortFile *out_file) {
    if (paths == NULL || !paths->initialized || out_file == NULL) {
        return PORT_PATH_ERR_INVALID;
    }
    memset(out_file, 0, sizeof(*out_file));

    char resolved[PORT_PATH_MAX];
    int rc = PORT_PATH_OK;
    const char *stdio_mode = NULL;

    if (mode == PORT_OPEN_READ) {
        rc = port_paths_resolve_read(paths, rel_path, resolved, sizeof(resolved));
        stdio_mode = "rb";
    } else if (mode == PORT_OPEN_WRITE) {
        rc = port_paths_resolve_write(paths, rel_path, resolved, sizeof(resolved));
        stdio_mode = "wb";
    } else if (mode == PORT_OPEN_READ_WRITE) {
        rc = port_paths_resolve_write(paths, rel_path, resolved, sizeof(resolved));
        stdio_mode = "rb+";
    } else {
        return PORT_PATH_ERR_INVALID;
    }

    if (rc != PORT_PATH_OK) {
        return rc;
    }

    FILE *fp = fopen(resolved, stdio_mode);
    if (fp == NULL) {
        return (mode == PORT_OPEN_READ) ? PORT_PATH_ERR_NOT_FOUND : PORT_PATH_ERR_IO;
    }

    out_file->fp = fp;
    out_file->mode = mode;
    out_file->is_open = true;
    return PORT_PATH_OK;
}

int port_file_read(PortFile *file, void *buf, size_t size, size_t *out_read) {
    if (file == NULL || !file->is_open || file->fp == NULL || (size > 0 && buf == NULL)) {
        return PORT_PATH_ERR_INVALID;
    }
    size_t got = (size > 0) ? fread(buf, 1, size, file->fp) : 0;
    if (out_read != NULL) {
        *out_read = got;
    }
    if (ferror(file->fp)) {
        return PORT_PATH_ERR_IO;
    }
    return PORT_PATH_OK;
}

int port_file_write(PortFile *file, const void *buf, size_t size, size_t *out_written) {
    if (file == NULL || !file->is_open || file->fp == NULL || (size > 0 && buf == NULL)) {
        return PORT_PATH_ERR_INVALID;
    }
    if (file->mode == PORT_OPEN_READ) {
        return PORT_PATH_ERR_READ_ONLY;
    }
    size_t put = (size > 0) ? fwrite(buf, 1, size, file->fp) : 0;
    if (out_written != NULL) {
        *out_written = put;
    }
    if (put != size || ferror(file->fp)) {
        return PORT_PATH_ERR_IO;
    }
    return PORT_PATH_OK;
}

int port_file_seek(PortFile *file, int64_t offset, int whence) {
    if (file == NULL || !file->is_open || file->fp == NULL) {
        return PORT_PATH_ERR_INVALID;
    }
    if (whence != SEEK_SET && whence != SEEK_CUR && whence != SEEK_END) {
        return PORT_PATH_ERR_INVALID;
    }
    if (fseek(file->fp, (long)offset, whence) != 0) {
        return PORT_PATH_ERR_IO;
    }
    return PORT_PATH_OK;
}

int port_file_tell(PortFile *file, int64_t *out_pos) {
    if (file == NULL || !file->is_open || file->fp == NULL || out_pos == NULL) {
        return PORT_PATH_ERR_INVALID;
    }
    long pos = ftell(file->fp);
    if (pos < 0) {
        return PORT_PATH_ERR_IO;
    }
    *out_pos = (int64_t)pos;
    return PORT_PATH_OK;
}

void port_file_close(PortFile *file) {
    if (file != NULL) {
        if (file->is_open && file->fp != NULL) {
            fclose(file->fp);
        }
        memset(file, 0, sizeof(*file));
    }
}

// --- Controlled self-test (shared by host oracle and PSP EBOOT) ---

static int ensure_dir_exists(const char *path) {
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

int port_paths_run_self_test(const char *scratch_dir, char *out_buf, size_t out_cap) {
    if (scratch_dir == NULL || out_buf == NULL || out_cap == 0) {
        return -1;
    }

    char res_dir[PORT_PATH_MAX];
    char data_dir[PORT_PATH_MAX];
    char save_dir[PORT_PATH_MAX];
    char synth_file[PORT_PATH_MAX];
    char orig_save[PORT_PATH_MAX];

    if (ensure_dir_exists(scratch_dir) != 0 ||
        join_bounded(res_dir, sizeof(res_dir), scratch_dir, "res") != 0 ||
        ensure_dir_exists(res_dir) != 0 ||
        join_bounded(data_dir, sizeof(data_dir), res_dir, "DaTa") != 0 ||
        ensure_dir_exists(data_dir) != 0 ||
        join_bounded(save_dir, sizeof(save_dir), scratch_dir, "save") != 0 ||
        ensure_dir_exists(save_dir) != 0 ||
        join_bounded(synth_file, sizeof(synth_file), data_dir, "MiXeD_CaSe.ReS") != 0 ||
        join_bounded(orig_save, sizeof(orig_save), save_dir, "curr.dat") != 0) {
        snprintf(out_buf, out_cap, "PATHS_ERR: failed to prepare scratch fixture dirs\n");
        return -2;
    }

    const char *payload = "SHOCK_M06_TEST_0123456789";
    FILE *fp = fopen(synth_file, "wb");
    if (fp == NULL) {
        snprintf(out_buf, out_cap, "PATHS_ERR: failed to create synthetic file\n");
        return -3;
    }
    fwrite(payload, 1, strlen(payload), fp);
    fclose(fp);

    const char *save_orig_bytes = "ORIGINAL_SAVE_V1";
    fp = fopen(orig_save, "wb");
    if (fp == NULL) {
        snprintf(out_buf, out_cap, "PATHS_ERR: failed to create original save file\n");
        return -4;
    }
    fwrite(save_orig_bytes, 1, strlen(save_orig_bytes), fp);
    fclose(fp);

    PortPaths paths;
    PortPathsConfig cfg = {res_dir, save_dir, false};
    if (port_paths_init(&paths, &cfg) != PORT_PATH_OK) {
        snprintf(out_buf, out_cap, "PATHS_ERR: init failed\n");
        return -5;
    }

    // 1. Read mixed-case synthetic file via lowercase query + seek/tell/read/close
    PortFile pf;
    if (port_file_open(&paths, "mixed_case.res", PORT_OPEN_READ, &pf) != PORT_PATH_OK) {
        port_paths_shutdown(&paths);
        snprintf(out_buf, out_cap, "PATHS_ERR: failed to open mixed-case file\n");
        return -6;
    }
    char slice[16];
    memset(slice, 0, sizeof(slice));
    size_t got = 0;
    int64_t pos = -1;
    if (port_file_seek(&pf, 6, SEEK_SET) != PORT_PATH_OK ||
        port_file_tell(&pf, &pos) != PORT_PATH_OK ||
        pos != 6 ||
        port_file_read(&pf, slice, 8, &got) != PORT_PATH_OK ||
        got != 8 ||
        strcmp(slice, "M06_TEST") != 0) {
        port_file_close(&pf);
        port_paths_shutdown(&paths);
        snprintf(out_buf, out_cap, "PATHS_ERR: seek/read mismatch (%s)\n", slice);
        return -7;
    }
    char tail[8];
    memset(tail, 0, sizeof(tail));
    if (port_file_seek(&pf, -4, SEEK_END) != PORT_PATH_OK ||
        port_file_read(&pf, tail, 4, &got) != PORT_PATH_OK ||
        got != 4 ||
        strcmp(tail, "6789") != 0) {
        port_file_close(&pf);
        port_paths_shutdown(&paths);
        snprintf(out_buf, out_cap, "PATHS_ERR: tail seek/read mismatch (%s)\n", tail);
        return -8;
    }
    port_file_close(&pf);
    port_file_close(&pf); // idempotent close

    // 2. Missing file, traversal, and oversized component rejections
    char tmp_out[PORT_PATH_MAX];
    int rc_missing = port_paths_resolve_read(&paths, "no_such_file.res", tmp_out, sizeof(tmp_out));
    int rc_trav = port_paths_resolve_read(&paths, "../escape.res", tmp_out, sizeof(tmp_out));
    int rc_abs = port_paths_resolve_read(&paths, "/etc/passwd", tmp_out, sizeof(tmp_out));
    char long_name[PORT_COMPONENT_MAX + 8];
    memset(long_name, 'a', sizeof(long_name) - 1);
    long_name[sizeof(long_name) - 1] = '\0';
    int rc_long = port_paths_resolve_read(&paths, long_name, tmp_out, sizeof(tmp_out));

    // 3. Duplicate case detection (storage-semantics independent unit check)
    const char *dup_entries[3] = {"alpha.res", "CybStrng.res", "CYBSTRNG.RES"};
    char dup_match[PORT_COMPONENT_MAX];
    int rc_dup = port_paths_match_entries(dup_entries, 3, "cybstrng.res", dup_match, sizeof(dup_match));

    // 4. Read-only save path error must not touch original save file
    port_paths_shutdown(&paths);
    PortPathsConfig ro_cfg = {res_dir, save_dir, true};
    if (port_paths_init(&paths, &ro_cfg) != PORT_PATH_OK) {
        snprintf(out_buf, out_cap, "PATHS_ERR: ro init failed\n");
        return -9;
    }
    PortFile ro_pf;
    int rc_ro_write = port_file_open(&paths, "curr.dat", PORT_OPEN_WRITE, &ro_pf);
    port_paths_shutdown(&paths);

    char verify_save[32];
    memset(verify_save, 0, sizeof(verify_save));
    fp = fopen(orig_save, "rb");
    size_t vgot = (fp != NULL) ? fread(verify_save, 1, sizeof(verify_save) - 1, fp) : 0;
    if (fp != NULL) {
        fclose(fp);
    }

    if (rc_missing != PORT_PATH_ERR_NOT_FOUND ||
        rc_trav != PORT_PATH_ERR_TRAVERSAL ||
        rc_abs != PORT_PATH_ERR_TRAVERSAL ||
        rc_long != PORT_PATH_ERR_TOO_LONG ||
        rc_dup != PORT_PATH_ERR_DUPLICATE_CASE ||
        rc_ro_write != PORT_PATH_ERR_READ_ONLY ||
        vgot != strlen(save_orig_bytes) ||
        strcmp(verify_save, save_orig_bytes) != 0) {
        snprintf(out_buf, out_cap,
                 "PATHS_ERR: miss=%d trav=%d abs=%d long=%d dup=%d ro=%d orig=%s\n",
                 rc_missing, rc_trav, rc_abs, rc_long, rc_dup, rc_ro_write, verify_save);
        return -10;
    }

    // Clean up temporary fixture files created inside scratch_dir
    remove(synth_file);
    remove(orig_save);
    rmdir(data_dir);
    rmdir(res_dir);
    rmdir(save_dir);

    int written = snprintf(out_buf, out_cap,
                           "PATHS_MIXED: slice=%s tail=%s\n"
                           "PATHS_ERRORS: miss=%d trav=%d abs=%d long=%d dup=%d ro=%d\n"
                           "PATHS_ORIG_SAVE: %s\n",
                           slice, tail, rc_missing, rc_trav, rc_abs, rc_long, rc_dup, rc_ro_write, verify_save);
    if (written < 0 || (size_t)written >= out_cap) {
        return -11;
    }
    return 0;
}

#ifdef SHOCKOLATE_PATHS_HOST_MAIN
int main(int argc, char **argv) {
    const char *scratch = (argc > 1) ? argv[1] : ".port/tmp/M06_host_scratch";
    char buf[512];
    int rc = port_paths_run_self_test(scratch, buf, sizeof(buf));
    if (rc != 0) {
        fprintf(stderr, "PATHS_TEST: FAIL (%d)\n%s", rc, buf);
        return 1;
    }
    printf("%sPATHS_TEST: PASS (0)\n", buf);
    return 0;
}
#endif
