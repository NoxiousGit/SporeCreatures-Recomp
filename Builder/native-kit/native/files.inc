/* Runtime of one AOT session. Core_FileIO owns its callbacks and decides success
 * by comparing the requested and transferred byte counts. Never expose a FILE *
 * or a native z_stream in the guest address space. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <fcntl.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifdef __clang__
/* The NDK-hosted Windows build locates SDK headers through explicit -I. */
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wnonportable-include-path"
#pragma clang diagnostic ignored "-Wignored-pragma-intrinsic"
#pragma clang diagnostic ignored "-Wpragma-pack"
#pragma clang diagnostic ignored "-Wmicrosoft-anon-tag"
#endif
#include <Windows.h>
#ifdef __clang__
#pragma clang diagnostic pop
#endif
#include <io.h>
#else
#include <unistd.h>
#include <errno.h>
#include <sys/stat.h>
#endif
#ifdef __ANDROID__
#include <zlib.h>
#endif

enum { IO_SLOTS = 32, IO_PATH = 1024, IO_STREAMS = 8 };
typedef struct {
#ifdef _WIN32
    wchar_t target[IO_PATH], pending[IO_PATH];
#else
    int directory;
    char target[256], pending[48];
#endif
    int failed;
} IOWrite;
static struct {
    FILE *fp;
    uint32_t token;
    int writing;
    IOWrite transaction;
} io_slots[IO_SLOTS];
static uint32_t io_generation, io_crc_va, io_sequence;

/* Commit only after all writes, sync and close succeed. The temporary name
 * contains '~', which cannot be addressed through the guest path parser. */
static int io_finish(IOWrite *tx, int commit) {
#ifdef _WIN32
    if (commit && MoveFileExW(tx->pending, tx->target,
                             MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return 0;
    DeleteFileW(tx->pending);
    return EOF;
#else
    int dir = tx->directory;
    int ok = commit && !renameat(dir, tx->pending, dir, tx->target);
    if (!ok) unlinkat(dir, tx->pending, 0);
    else (void)fsync(dir);
    close(dir);
    return ok ? 0 : EOF;
#endif
}

static int io_close(unsigned i, int commit) {
    FILE *fp = io_slots[i].fp;
    io_slots[i].fp = NULL;
    if (!io_slots[i].writing) return fclose(fp);
    IOWrite *tx = &io_slots[i].transaction;
    int ok = commit && !tx->failed && !ferror(fp) && !fflush(fp);
#ifdef _WIN32
    if (ok && _commit(_fileno(fp))) ok = 0;
#else
    if (ok && fsync(fileno(fp))) ok = 0;
#endif
    if (fclose(fp)) ok = 0;
    return io_finish(tx, ok);
}

/* The verified IPA only contains ASCII filenames. Reject drive letters, ADS,
 * backslashes, empty components and traversal before any host access. */
static int io_component(const char *s, size_t n) {
    if (!n || n > 255 || s[n-1] == '.' || s[n-1] == ' ') return 0;
    for (size_t i = 0; i < n; ++i) {
        unsigned char c = (unsigned char)s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-' || c == ' '))
            return 0;
    }
    return 1;
}

static FILE *io_open_at(const char *path, const char *mode, IOWrite *tx) {
    int writing = !strcmp(mode, "wb") || !strcmp(mode, "w");
    if (writing && !tx) return NULL;
    if (writing) tx->failed = 0;
    if (!writing && strcmp(mode, "rb") && strcmp(mode, "r")) return NULL;
    const char *base;
    if (!strncmp(path, "/Game/", 6) && !writing) {
        base = gameDir;
        path += 6;
    } else if (!strncmp(path, "/Documents/", 11)) {
        base = saveDir;
        path += 11;
    } else return NULL;
    if (!base || !*base || strlen(path) >= IO_PATH) return NULL;
    for (const char *p = path;;) {
        const char *slash = strchr(p, '/');
        if (!io_component(p, slash ? (size_t)(slash - p) : strlen(p))) return NULL;
        if (!slash) break;
        p = slash + 1;
    }

#ifdef _WIN32
    /* The directories come from the host. Reject reparse points in every
     * guest-supplied component, and disable traversal of the final one. */
    wchar_t file[IO_PATH];
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, base, -1, file, IO_PATH);
    if (!n || n + strlen(path) >= IO_PATH) return NULL;
    size_t end = (size_t)n - 1;
    const char *p = path;
    do {
        DWORD attr = GetFileAttributesW(file);
        if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY) ||
            (attr & FILE_ATTRIBUTE_REPARSE_POINT)) return NULL;
        size_t len = strcspn(p, "./");
        if ((len == 3 && (!_strnicmp(p,"con",3) || !_strnicmp(p,"aux",3) ||
                          !_strnicmp(p,"prn",3) || !_strnicmp(p,"nul",3))) ||
            (len == 4 && (!_strnicmp(p,"com",3) || !_strnicmp(p,"lpt",3)) &&
             p[3] >= '0' && p[3] <= '9')) return NULL;
        file[end++] = L'\\';
        while (*p && *p != '/') file[end++] = (wchar_t)*p++;
        file[end] = 0;
    } while (*p && *++p);
    HANDLE h = INVALID_HANDLE_VALUE;
    if (writing) {
        DWORD attr = GetFileAttributesW(file);
        if (attr == INVALID_FILE_ATTRIBUTES) {
            if (GetLastError() != ERROR_FILE_NOT_FOUND) return NULL;
        } else if (attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT |
                           FILE_ATTRIBUTE_READONLY)) return NULL;
        memcpy(tx->target, file, (end+1) * sizeof *file);
        while (end && file[end-1] != L'\\') --end;
        if (end + 40 >= IO_PATH) return NULL;
        memcpy(tx->pending, file, end * sizeof *file);
        for (int j = 0; j < 64; ++j) {
            swprintf(tx->pending + end, IO_PATH - end, L"~save-%08lx-%08x.tmp",
                     (unsigned long)GetCurrentProcessId(), (unsigned)++io_sequence);
            h = CreateFileW(tx->pending, GENERIC_WRITE, 0, NULL, CREATE_NEW,
                            FILE_FLAG_OPEN_REPARSE_POINT, NULL);
            if (h != INVALID_HANDLE_VALUE || GetLastError() != ERROR_FILE_EXISTS) break;
        }
    } else {
        h = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL,
                        OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    }
    if (h == INVALID_HANDLE_VALUE) return NULL;
    BY_HANDLE_FILE_INFORMATION info;
    if (GetFileType(h) != FILE_TYPE_DISK || !GetFileInformationByHandle(h, &info) ||
        info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) {
        CloseHandle(h);
        if (writing) io_finish(tx, 0);
        return NULL;
    }
    int fd = _open_osfhandle((intptr_t)h, _O_BINARY | (writing ? _O_WRONLY : _O_RDONLY));
    if (fd < 0) {
        CloseHandle(h);
        if (writing) io_finish(tx, 0);
        return NULL;
    }
    FILE *fp = _fdopen(fd, writing ? "wb" : "rb");
    if (!fp) _close(fd);
#else
    int dir = open(base, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (dir < 0) return NULL;
    const char *slash;
    while ((slash = strchr(path, '/'))) {
        char component[256];
        size_t n = (size_t)(slash - path);
        memcpy(component, path, n);
        component[n] = 0;
        int next = openat(dir, component, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        close(dir);
        if (next < 0) return NULL;
        dir = next;
        path = slash + 1;
    }
    struct stat st;
    int fd = -1;
    if (writing) {
        int exists = !fstatat(dir, path, &st, AT_SYMLINK_NOFOLLOW);
        if ((exists && !S_ISREG(st.st_mode)) || (!exists && errno != ENOENT)) {
            close(dir);
            return NULL;
        }
        tx->directory = dir;
        memcpy(tx->target, path, strlen(path)+1);
        for (int j = 0; j < 64; ++j) {
            snprintf(tx->pending, sizeof tx->pending, "~save-%08x-%08x.tmp",
                     (unsigned)getpid(), (unsigned)++io_sequence);
            fd = openat(dir, tx->pending, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
            if (fd >= 0 || errno != EEXIST) break;
        }
    } else fd = openat(dir, path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    if (!writing || fd < 0) close(dir);
    if (fd < 0) return NULL;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode)) {
        close(fd);
        if (writing) io_finish(tx, 0);
        return NULL;
    }
    FILE *fp = fdopen(fd, writing ? "wb" : "rb");
    if (!fp) close(fd);
#endif
    if (!fp && writing) io_finish(tx, 0);
    /* Core_FileIO compares the count returned by fwrite before its callback. */
    if (fp && writing) setvbuf(fp, NULL, _IONBF, 0);
    return fp;
}

static FILE *io_open(const char *path, const char *mode) {
    return io_open_at(path, mode, NULL);
}

/* The game's minizip functions index the 32-bit CRC table themselves. */
static uint32_t io_crc_table[256];
static void io_init_crc(void) {
    if (io_crc_table[1]) return;
    for (unsigned i = 0; i < 256; ++i) {
        uint32_t v = i;
        for (int j = 0; j < 8; ++j) v = (v >> 1) ^ ((v & 1) ? 0xedb88320u : 0);
        io_crc_table[i] = v;
    }
}

#ifdef __ANDROID__
/* iOS ILP32 z_stream is 56 bytes. The native implementation has wider
 * pointers, totals and checksums. Only transfer the public scalar fields. */
typedef struct {
    z_stream z;
    uint32_t guest;
    int compressing;
} IOStream;
static IOStream io_streams[IO_STREAMS];

static int io_zlib(const char *name, uint32_t *r) {
    int compressing = name[1] == 'd';
    int init = !strcmp(name, "_deflateInit2_") || !strcmp(name, "_inflateInit2_");
    int end = !strcmp(name, "_deflateEnd") || !strcmp(name, "_inflateEnd");
    if (!init && !end && strcmp(name, "_deflate") && strcmp(name, "_inflate")) return 0;
    uint32_t a = r[0];
    if (!a) { r[0] = Z_STREAM_ERROR; return 1; }
    writable(a, 56);
    int slot = -1;
    for (int i = 0; i < IO_STREAMS; ++i) {
        if (io_streams[i].guest == a) {
            if (init || io_streams[i].compressing != compressing) {
                r[0] = Z_STREAM_ERROR;
                return 1;
            }
            slot = i;
            break;
        }
        if (init && !io_streams[i].guest) slot = i;
    }
    if (slot < 0) { r[0] = init ? Z_MEM_ERROR : Z_STREAM_ERROR; return 1; }
    IOStream *stream = &io_streams[slot];
    z_stream *z = &stream->z;
    int status;
    if (init) {
        if (compressing) ptr(r[13], 16);
        uint32_t version = compressing ? word(r[13]+8) : r[2];
        uint32_t size = compressing ? word(r[13]+12) : r[3];
        if (!version || str(version)[0] != ZLIB_VERSION[0] || size != 56) {
            r[0] = Z_VERSION_ERROR;
            return 1;
        }
        if (word(a+32) || word(a+36)) fail("zlib custom guest allocator");
        memset(stream, 0, sizeof *stream);
        status = compressing
            ? deflateInit2(z, (int)r[1], (int)r[2], (int)r[3],
                           (int)word(r[13]), (int)word(r[13]+4))
            : inflateInit2(z, (int)r[1]);
        if (status != Z_OK) { r[0] = status; return 1; }
        stream->guest = a;
        stream->compressing = compressing;
        put(a+28, 0x71000000u + (uint32_t)slot);
    } else if (end) {
        status = compressing ? deflateEnd(z) : inflateEnd(z);
        stream->guest = 0;
        put(a+28, 0);
    } else {
        uint32_t in = word(a), ni = word(a+4), out = word(a+12), no = word(a+16);
        z->next_in = in ? ptr(in, ni) : NULL;
        z->next_out = out ? writable(out, no) : NULL;
        z->avail_in = ni;
        z->avail_out = no;
        status = compressing ? deflate(z, (int)r[1]) : inflate(z, (int)r[1]);
        put(a, in + (ni - z->avail_in));
        put(a+4, z->avail_in);
        put(a+12, out + (no - z->avail_out));
        put(a+16, z->avail_out);
    }
    put(a+8, (uint32_t)z->total_in);
    put(a+20, (uint32_t)z->total_out);
    put(a+24, z->msg ? string(z->msg) : 0);
    put(a+44, (uint32_t)z->data_type);
    put(a+48, (uint32_t)z->adler);
    r[0] = (uint32_t)status;
    return 1;
}
#endif

static int files(const char *name, uint32_t *r) {
    if (!strcmp(name, "_get_crc_table")) {
        if (!io_crc_va) {
            io_init_crc();
            io_crc_va = alloc(sizeof io_crc_table);
            memcpy(writable(io_crc_va, sizeof io_crc_table), io_crc_table, sizeof io_crc_table);
        }
        r[0] = io_crc_va;
        return 1;
    }
    if (!strcmp(name, "_crc32")) {
        if (!r[1]) { r[0] = 0; return 1; }
        const uint8_t *p = ptr(r[1], r[2]);
        io_init_crc();
        uint32_t crc = ~r[0];
        for (uint32_t j = 0; j < r[2]; ++j)
            crc = io_crc_table[(crc ^ p[j]) & 255] ^ (crc >> 8);
        r[0] = ~crc;
        return 1;
    }
#ifdef __ANDROID__
    if (name[0] == '_' && (name[1] == 'd' || name[1] == 'i')) return io_zlib(name, r);
#endif
    if (name[0] != '_' || name[1] != 'f') return 0;
    if (!strcmp(name, "_fopen")) {
        const char *path = str(r[0]), *mode = str(r[1]);
        r[0] = 0;
        for (unsigned i = 0; i < IO_SLOTS; ++i) {
            if (io_slots[i].fp) continue;
            FILE *fp = mode[0] == 'w' ? io_open_at(path, mode, &io_slots[i].transaction)
                                      : io_open(path, mode);
            if (fp) {
                io_slots[i].fp = fp;
                io_slots[i].writing = mode[0] == 'w';
                io_slots[i].token = r[0] = 0x72000000u | ((++io_generation & 0x7ffff) << 5) | i;
            }
            break;
        }
        return 1;
    }
    int read_op = !strcmp(name, "_fread"), write_op = !strcmp(name, "_fwrite");
    if (!read_op && !write_op && strcmp(name, "_fclose") && strcmp(name, "_ferror") &&
        strcmp(name, "_fseek") && strcmp(name, "_ftell")) return 0;
    uint32_t token = r[(read_op || write_op) ? 3 : 0];
    unsigned i = token & (IO_SLOTS-1);
    FILE *fp = io_slots[i].fp;
    if (!fp || io_slots[i].token != token) fail("invalid file handle %08x", token);
    if (read_op || write_op) {
        uint64_t bytes = (uint64_t)r[1] * r[2];
        if (bytes > UINT32_MAX || write_op != io_slots[i].writing) fail("invalid %s", name);
        if (!bytes) r[0] = 0;
        else if (read_op) r[0] = (uint32_t)fread(writable(r[0], bytes), r[1], r[2], fp);
        else {
            r[0] = (uint32_t)fwrite(ptr(r[0], bytes), r[1], r[2], fp);
            if (r[0] != r[2]) io_slots[i].transaction.failed = 1;
        }
    } else if (!strcmp(name, "_fclose")) {
        r[0] = (uint32_t)io_close(i, 1);
    } else if (!strcmp(name, "_ferror")) r[0] = (uint32_t)ferror(fp);
    else if (!strcmp(name, "_ftell")) {
        long pos = ftell(fp);
        r[0] = pos < 0 || pos > INT32_MAX ? UINT32_MAX : (uint32_t)pos;
        if (r[0] == UINT32_MAX && io_slots[i].writing) io_slots[i].transaction.failed = 1;
    } else {
        r[0] = r[2] > 2 ? UINT32_MAX : (uint32_t)fseek(fp, (int32_t)r[1], (int)r[2]);
        if (r[0] && io_slots[i].writing) io_slots[i].transaction.failed = 1;
    }
    return 1;
}

static void files_end(void) {
    for (int i = 0; i < IO_SLOTS; ++i) {
        if (io_slots[i].fp) io_close(i, 0);
    }
    io_crc_va = 0;
#ifdef __ANDROID__
    for (int i = 0; i < IO_STREAMS; ++i) {
        IOStream *s = &io_streams[i];
        if (!s->guest) continue;
        if (s->compressing) deflateEnd(&s->z);
        else inflateEnd(&s->z);
        s->guest = 0;
    }
#endif
}
