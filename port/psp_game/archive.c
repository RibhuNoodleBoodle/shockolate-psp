// Immutable RES files have independent stdio cursors. Only the four most
// recently read archives retain physical streams. RES runs on the game thread.
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern FILE *fopen_caseless(const char *, const char *);
extern void psp_boot_trace(const char *);

typedef struct Archive {
    FILE *stream;
    long position, length;
    char path[];
} Archive;

enum { LIMIT = 4 };
static Archive *recent[LIMIT];
static unsigned live, peak;

void psp_archive_stats(unsigned *current, unsigned *maximum) {
    *current = live;
    *maximum = peak;
}

static void park(unsigned i) {
    Archive *a = recent[i];
    fclose(a->stream);
    a->stream = NULL;
    --live;
    for (; i < live; ++i)
        recent[i] = recent[i + 1];
    recent[live] = NULL;
}

static int activate(Archive *a) {
    unsigned i = 0;
    if (!a->stream) {
        if (live == LIMIT)
            park(live - 1);
        a->stream = fopen_caseless(a->path, "rb");
        if (!a->stream) {
            int err = errno;
            char line[160];
            snprintf(line, sizeof line, "archive open failed %s errno=%d live=%u", a->path, err, live);
            psp_boot_trace(line);
            errno = err;
            return -1;
        }
        i = live++;
        if (live > peak)
            peak = live;
    } else {
        while (recent[i] != a)
            ++i;
    }
    memmove(recent + 1, recent, i * sizeof(*recent));
    recent[0] = a;
    return 0;
}

static int release(void *cookie) {
    for (unsigned i = 0; i < live; ++i)
        if (recent[i] == cookie) {
            park(i);
            break;
        }
    free(cookie);
    return 0;
}

static int read_archive(void *cookie, char *buf, _READ_WRITE_BUFSIZE_TYPE size) {
    Archive *a = cookie;
    if (activate(a) || fseek(a->stream, a->position, SEEK_SET))
        return -1;
    size_t got = fread(buf, 1, size, a->stream);
    a->position += got;
    return !got && ferror(a->stream) ? -1 : (int)got;
}

static fpos_t seek_archive(void *cookie, fpos_t offset, int mode) {
    Archive *a = cookie;
    int64_t base = mode == SEEK_SET ? 0 : mode == SEEK_CUR ? a->position : a->length;
    if (offset < -base || offset > INT32_MAX - base) {
        errno = EINVAL;
        return -1;
    }
    return a->position = base + offset;
}

FILE *psp_open_archive(const char *path) {
    if (strncmp(path, "res/data/", 9))
        return fopen_caseless(path, "rb");
    Archive *a = calloc(1, sizeof(*a) + strlen(path) + 1);
    if (!a)
        return NULL;
    strcpy(a->path, path);
    if (!activate(a) && !fseek(a->stream, 0, SEEK_END) && (a->length = ftell(a->stream)) >= 0) {
        FILE *fp = funopen(a, read_archive, NULL, seek_archive, release);
        if (fp)
            return fp;
    }
    int err = errno;
    release(a);
    errno = err;
    return NULL;
}
