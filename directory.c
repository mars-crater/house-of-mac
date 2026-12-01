#include "rt.h"
#include "handles.h"
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>

char *rt_host_path(const char *);
static void close_directory_fd(HObj *h) { close(h->fd); }

// System.IO's recursive enumerator opens child directories relative to the
// parent handle. OBJECT_ATTRIBUTES points to a counted UTF-16 name.
void I_ntdll_dll_NtCreateFile(CPU *c) {
    uint64_t out = A0, attr = A2, ios = A3;
    if (!out || !attr || !ios) { RET(0xc000000d); return; }
    uint32_t status = 0xc00000bb;
    wr64(out, 0);
    uint64_t root = rd64(attr+8), name = rd64(attr+16);
    if (!name || (uint32_t)AN(7) != 1 || !(AN(8) & 1)) goto done;
    size_t bytes = rd16(name);
    if (!bytes || bytes % 2 || !rd64(name+8)) { status = 0xc000000d; goto done; }
    uint16_t *wide = calloc(1, bytes+2);
    if (!wide) { status = 0xc0000017; goto done; }
    memcpy(wide, PTR(rd64(name+8)), bytes);
    char *part = w16_to_utf8(wide), *path = NULL;
    free(wide);
    if (root) {
        h_lock();
        HObj *parent = h_get(root);
        if (parent && parent->type == HT_FILE && parent->name &&
            !strpbrk(part, "/\\") && strcmp(part, "..") && strcmp(part, "."))
            asprintf(&path, "%s/%s", parent->name, part);
        h_unlock();
    } else {
        path = rt_host_path(!strncmp(part, "\\??\\", 4) ? part+4 : part);
    }
    free(part);
    if (!path) { status = 0xc000003a; goto done; }
    int fd = open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) {
        status = errno == EACCES ? 0xc0000022 : errno == ENOTDIR ? 0xc0000103 : 0xc0000034;
        free(path);
    } else {
        HObj *dir = h_alloc(HT_FILE);
        dir->fd = fd; dir->name = path; dir->close = close_directory_fd;
        wr64(out, h_new(dir)); status = 0;
    }
done:
    if (status && getenv("HOUSEPARTY_TRACE_DIRECTORY"))
        rt_log("[directory] NtCreateFile root=%llx disposition=%u options=%x status=%x\n",
               (unsigned long long)root, (unsigned)AN(7), (unsigned)AN(8), status);
    wr64(ios, status); wr64(ios+8, status ? 0 : 1); RET(status);
}

void I_ntdll_dll_RtlNtStatusToDosError(CPU *c) {
    switch ((uint32_t)A0) {
        case 0: RET(0); break;
        case 0x80000006: RET(18); break;
        case 0xc0000003: RET(124); break;
        case 0xc0000008: RET(6); break;
        case 0xc000000d: RET(87); break;
        case 0xc0000017: RET(8); break;
        case 0xc0000022: RET(5); break;
        case 0xc0000023: RET(122); break;
        case 0xc0000034: RET(2); break;
        case 0xc000003a: RET(3); break;
        case 0xc00000bb: RET(50); break;
        case 0xc0000103: RET(267); break;
        default: RET(317); break;
    }
}

typedef struct {
    DIR *dir;
    void (*close)(HObj *);
} DirectoryCursor;

static void close_cursor(HObj *h) {
    DirectoryCursor *cursor = h->data;
    closedir(cursor->dir);
    h->data = NULL;
    cursor->close(h);
    free(cursor);
}

static uint64_t file_time(struct timespec t) {
    return (t.tv_sec + 11644473600ull) * 10000000 + t.tv_nsec / 100;
}

// Synchronous, unfiltered NtQueryDirectoryFile, used by System.IO. One
// entry per call is valid even when ReturnSingleEntry is false.
void I_ntdll_dll_NtQueryDirectoryFile(CPU *c) {
    uint64_t ios = AN(4), out = AN(5);
    uint32_t cap = AN(6), cls = AN(7), offset;
    uint32_t status = 0, bytes = 0;
    if (!ios || !out) { RET(0xc000000d); return; }
    switch (cls) {
        case 1: offset = 64; break; // FileDirectoryInformation
        case 2: offset = 68; break; // FileFullDirectoryInformation
        case 3: offset = 94; break; // FileBothDirectoryInformation
        case 12: offset = 12; break; // FileNamesInformation
        case 37: offset = 104; break; // FileIdBothDirectoryInformation
        default: status = 0xc0000003; goto done;
    }
    if (A1 || A2 || AN(9)) { status = 0xc00000bb; goto done; }
    h_lock();
    HObj *h = h_get(A0);
    if (!h || h->type != HT_FILE) { status = 0xc0000008; goto unlock; }
    DirectoryCursor *cursor = h->data;
    if (!cursor) {
        DIR *dir = opendir(h->name);
        if (!dir) { status = 0xc0000103; goto unlock; }
        cursor = calloc(1, sizeof *cursor);
        if (!cursor) { closedir(dir); status = 0xc0000017; goto unlock; }
        cursor->dir = dir;
        cursor->close = h->close;
        h->close = close_cursor;
        h->data = cursor;
    }
    if ((uint8_t)AN(10)) rewinddir(cursor->dir); // BOOLEAN: padding in the argument slot is undefined
    for (;;) {
        long pos = telldir(cursor->dir);
        struct dirent *entry = readdir(cursor->dir);
        if (!entry) { status = 0x80000006; break; }
        struct stat st;
        if (fstatat(dirfd(cursor->dir), entry->d_name, &st, AT_SYMLINK_NOFOLLOW)) continue;
        uint16_t *name = utf8_to_w16(entry->d_name);
        uint32_t len = w16len(name) * 2;
        if (cap < offset + len) {
            seekdir(cursor->dir, pos); free(name); status = 0xc0000023; break;
        }
        bytes = offset + len;
        memset(PTR(out), 0, offset);
        if (cls != 12) {
            wr64(out+8, file_time(st.st_birthtimespec)); wr64(out+16, file_time(st.st_atimespec));
            wr64(out+24, file_time(st.st_mtimespec)); wr64(out+32, file_time(st.st_ctimespec));
            wr64(out+40, st.st_size); wr64(out+48, st.st_blocks * 512);
            wr32(out+56, S_ISDIR(st.st_mode) ? 16 : S_ISLNK(st.st_mode) ? 1024 : 128);
            if (cls == 37) wr64(out+96, st.st_ino);
        }
        wr32(out + (cls == 12 ? 8 : 60), len);
        memcpy(PTR(out+offset), name, len); free(name);
        break;
    }
unlock:
    h_unlock();
done:
    if (getenv("HOUSEPARTY_TRACE_DIRECTORY")) {
        static unsigned calls;
        unsigned n = __atomic_add_fetch(&calls, 1, __ATOMIC_RELAXED);
        if (n < 40 || !(n % 100000))
            rt_log("[directory] #%u handle %llx class %u restart %u status %x bytes %u\n",
                   n, (unsigned long long)A0, cls, (uint8_t)AN(10), status, bytes);
    }
    wr64(ios, status); wr64(ios+8, bytes); RET(status);
}
