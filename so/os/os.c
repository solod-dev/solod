// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#if __STDC_HOSTED__

#define _FILE_OFFSET_BITS 64  // 64-bit offsets on 32-bit glibc

#include "so/os/os.h"
#include "so/crand/crand.h"
#include "so/strconv/strconv.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

#if defined(_WIN32)
#include <direct.h>
#include <io.h>
#include <wchar.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

so_error os_err_closed = errors_new("os: file already closed");
so_error os_err_exist = errors_new("os: file already exists");
so_error os_err_invalid = errors_new("os: invalid argument");
so_error os_err_is_dir = errors_new("os: is a directory");
so_error os_err_not_dir = errors_new("os: not a directory");
so_error os_err_not_exist = errors_new("os: file does not exist");
so_error os_err_permission = errors_new("os: permission denied");
so_error os_err_io = errors_new("os: input/output error");

// max_rw is the most bytes one read or write system call transfers.
enum { max_rw = 1 << 30 };

// map_errno returns the error for the errno value e.
static so_error* map_errno(int e) {
    switch (e) {
        case ENOENT:
            return &os_err_not_exist;
        case EEXIST:
        case ENOTEMPTY:
            return &os_err_exist;
        case EACCES:
        case EPERM:
            return &os_err_permission;
        case EISDIR:
            return &os_err_is_dir;
        case ENOTDIR:
            return &os_err_not_dir;
        case EINVAL:
        case ENAMETOOLONG:
            return &os_err_invalid;
        default:
            return &os_err_io;
    }
}

// c_path copies name into buf as a NUL-terminated string. It returns false
// if name is too long or contains a NUL byte.
static bool c_path(so_string name, char buf[os_max_path_len + 1]) {
    if (name.len > os_max_path_len) return false;
    if (name.len > 0 && memchr(name.data, 0, (size_t)name.len) != NULL) return false;
    if (name.len > 0) memcpy(buf, name.data, (size_t)name.len);
    buf[name.len] = '\0';
    return true;
}

// --- System calls ---
//
// The sys_ functions return 0 on success and an errno value on failure.

#if defined(_WIN32)

// wide_path converts the UTF-8 path to UTF-16 in buf. It returns false if
// path is not valid UTF-8 or does not fit.
static bool wide_path(const char* path, wchar_t buf[os_max_path_len + 1]) {
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, buf, os_max_path_len + 1) != 0;
}

static int sys_open(const char* path, int flag, os_file_mode perm, int* fd) {
    wchar_t wpath[os_max_path_len + 1];
    if (!wide_path(path, wpath)) return EINVAL;
    int oflag = _O_BINARY | _O_NOINHERIT;
    switch (flag & (os_o_rdonly | os_o_wronly | os_o_rdwr)) {
        case os_o_wronly:
            oflag |= _O_WRONLY;
            break;
        case os_o_rdwr:
            oflag |= _O_RDWR;
            break;
        default:
            oflag |= _O_RDONLY;
            break;
    }
    if (flag & os_o_append) oflag |= _O_APPEND;
    if (flag & os_o_create) oflag |= _O_CREAT;
    if (flag & os_o_excl) oflag |= _O_EXCL;
    if (flag & os_o_trunc) oflag |= _O_TRUNC;
    int pmode = _S_IREAD | ((perm & 0200) ? _S_IWRITE : 0);
    *fd = _wopen(wpath, oflag, pmode);
    return *fd < 0 ? errno : 0;
}

static int sys_read(int fd, so_byte* buf, so_int len, so_int* n) {
    int m = _read(fd, buf, (unsigned)len);
    *n = m < 0 ? 0 : m;
    return m < 0 ? errno : 0;
}

static int sys_write(int fd, const so_byte* buf, so_int len, so_int* n) {
    int m = _write(fd, buf, (unsigned)len);
    *n = m < 0 ? 0 : m;
    return m < 0 ? errno : 0;
}

static int sys_seek(int fd, int64_t offset, int whence, int64_t* abs) {
    *abs = _lseeki64(fd, offset, whence);
    return *abs < 0 ? errno : 0;
}

static int sys_sync(int fd) {
    return _commit(fd) != 0 ? errno : 0;
}

static int sys_close(int fd) {
    return _close(fd) != 0 ? errno : 0;
}

static int sys_unlink(const char* path) {
    wchar_t wpath[os_max_path_len + 1];
    if (!wide_path(path, wpath)) return EINVAL;
    return _wunlink(wpath) != 0 ? errno : 0;
}

static int sys_rmdir(const char* path) {
    wchar_t wpath[os_max_path_len + 1];
    if (!wide_path(path, wpath)) return EINVAL;
    return _wrmdir(wpath) != 0 ? errno : 0;
}

// win_errno converts a Windows error code to an errno value.
static int win_errno(DWORD e) {
    switch (e) {
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
            return ENOENT;
        case ERROR_ACCESS_DENIED:
        case ERROR_SHARING_VIOLATION:
            return EACCES;
        case ERROR_ALREADY_EXISTS:
        case ERROR_FILE_EXISTS:
            return EEXIST;
        case ERROR_DIR_NOT_EMPTY:
            return ENOTEMPTY;
        case ERROR_INVALID_NAME:
        case ERROR_INVALID_PARAMETER:
        case ERROR_FILENAME_EXCED_RANGE:
            return EINVAL;
        default:
            return EIO;
    }
}

static int sys_rename(const char* from, const char* to) {
    wchar_t wfrom[os_max_path_len + 1], wto[os_max_path_len + 1];
    if (!wide_path(from, wfrom) || !wide_path(to, wto)) return EINVAL;
    // Unlike _wrename, MoveFileExW replaces an existing file, as on POSIX.
    return MoveFileExW(wfrom, wto, MOVEFILE_REPLACE_EXISTING) ? 0 : win_errno(GetLastError());
}

static int sys_mkdir(const char* path, os_file_mode perm) {
    wchar_t wpath[os_max_path_len + 1];
    if (!wide_path(path, wpath)) return EINVAL;
    return _wmkdir(wpath) != 0 ? errno : 0;
}

static so_string sys_temp_dir(so_bytes buf) {
    wchar_t wdir[os_max_path_len + 1];
    DWORD n = GetTempPathW(so_countof(wdir), wdir);
    if (n == 0 || n >= so_countof(wdir)) return (so_string){0};
    // Drop the trailing backslash, but keep the root of a drive (C:\).
    if (!(n == 3 && wdir[1] == L':') && wdir[n - 1] == L'\\') n--;
    int m = WideCharToMultiByte(CP_UTF8, 0, wdir, (int)n, (char*)buf.data, os_max_path_len, NULL, NULL);
    if (m <= 0) return (so_string){0};
    return (so_string){buf.data, m};
}

#else  // POSIX

static int sys_open(const char* path, int flag, os_file_mode perm, int* fd) {
    int oflag = O_CLOEXEC;
    switch (flag & (os_o_rdonly | os_o_wronly | os_o_rdwr)) {
        case os_o_wronly:
            oflag |= O_WRONLY;
            break;
        case os_o_rdwr:
            oflag |= O_RDWR;
            break;
        default:
            oflag |= O_RDONLY;
            break;
    }
    if (flag & os_o_append) oflag |= O_APPEND;
    if (flag & os_o_create) oflag |= O_CREAT;
    if (flag & os_o_excl) oflag |= O_EXCL;
    if (flag & os_o_trunc) oflag |= O_TRUNC;
    do {
        *fd = open(path, oflag, (unsigned)(perm & os_mode_perm));
    } while (*fd < 0 && errno == EINTR);
    return *fd < 0 ? errno : 0;
}

static int sys_read(int fd, so_byte* buf, so_int len, so_int* n) {
    ssize_t m;
    do {
        m = read(fd, buf, (size_t)len);
    } while (m < 0 && errno == EINTR);
    *n = m < 0 ? 0 : (so_int)m;
    return m < 0 ? errno : 0;
}

static int sys_write(int fd, const so_byte* buf, so_int len, so_int* n) {
    ssize_t m;
    do {
        m = write(fd, buf, (size_t)len);
    } while (m < 0 && errno == EINTR);
    *n = m < 0 ? 0 : (so_int)m;
    return m < 0 ? errno : 0;
}

static int sys_seek(int fd, int64_t offset, int whence, int64_t* abs) {
    off_t off = lseek(fd, (off_t)offset, whence);
    *abs = (int64_t)off;
    return off < 0 ? errno : 0;
}

static int sys_sync(int fd) {
    int r;
    do {
        r = fsync(fd);
    } while (r != 0 && errno == EINTR);
    return r != 0 ? errno : 0;
}

static int sys_close(int fd) {
    // Don't retry on EINTR: the descriptor may be gone already.
    return close(fd) != 0 ? errno : 0;
}

static int sys_unlink(const char* path) {
    return unlink(path) != 0 ? errno : 0;
}

static int sys_rmdir(const char* path) {
    return rmdir(path) != 0 ? errno : 0;
}

static int sys_rename(const char* from, const char* to) {
    return rename(from, to) != 0 ? errno : 0;
}

static int sys_mkdir(const char* path, os_file_mode perm) {
    return mkdir(path, (mode_t)(perm & os_mode_perm)) != 0 ? errno : 0;
}

static so_string sys_temp_dir(so_bytes buf) {
    const char* dir = getenv("TMPDIR");
    if (dir == NULL || dir[0] == '\0') dir = "/tmp";
    size_t n = strlen(dir);
    if (n > os_max_path_len) return (so_string){0};
    memcpy(buf.data, dir, n);
    return (so_string){buf.data, (so_int)n};
}

#endif  // POSIX

// --- Opening files ---

so_error* os_open(so_string name, os_file* f) {
    return os_open_file(name, os_o_rdonly, 0, f);
}

so_error* os_create(so_string name, os_file* f) {
    return os_open_file(name, os_o_rdwr | os_o_create | os_o_trunc, 0666, f);
}

so_error* os_open_file(so_string name, int flag, os_file_mode perm, os_file* f) {
    *f = (os_file){0};
    const int known = os_o_wronly | os_o_rdwr | os_o_append | os_o_create | os_o_excl | os_o_trunc;
    if ((flag & ~known) != 0 || (flag & (os_o_wronly | os_o_rdwr)) == (os_o_wronly | os_o_rdwr)) return &os_err_invalid;
    char path[os_max_path_len + 1];
    if (!c_path(name, path)) return &os_err_invalid;
    int fd;
    int e = sys_open(path, flag, perm, &fd);
    if (e != 0) return map_errno(e);
    *f = (os_file){.fd = fd, .open = true};
    return NULL;
}

os_file os_stdin(void) {
    return (os_file){.fd = 0, .open = true};
}

os_file os_stdout(void) {
    return (os_file){.fd = 1, .open = true};
}

os_file os_stderr(void) {
    return (os_file){.fd = 2, .open = true};
}

// --- File operations ---

// invalid_err returns the reason f is not usable for I/O.
static so_error* invalid_err(const os_file* f) {
    return f->closed ? &os_err_closed : &os_err_invalid;
}

so_error* os_file_read(os_file* f, so_bytes p, so_int* n) {
    so_int m = 0;
    if (n == NULL) n = &m;
    *n = 0;
    if (!f->open) return invalid_err(f);
    if (p.len == 0) return NULL;
    so_int len = p.len < max_rw ? p.len : max_rw;
    int e = sys_read(f->fd, p.data, len, n);
    if (e != 0) return map_errno(e);
    if (*n == 0) return &io_eof;
    return NULL;
}

so_error* os_file_write(os_file* f, so_bytes p, so_int* n) {
    so_int m = 0;
    if (n == NULL) n = &m;
    *n = 0;
    if (!f->open) return invalid_err(f);
    // A write system call may write fewer bytes than asked,
    // so keep writing until all of p is written.
    while (*n < p.len) {
        so_int len = p.len - *n < max_rw ? p.len - *n : max_rw;
        so_int nw = 0;
        int e = sys_write(f->fd, p.data + *n, len, &nw);
        if (e != 0) return map_errno(e);
        if (nw == 0) return &io_err_short_write;
        *n += nw;
    }
    return NULL;
}

so_error* os_file_write_string(os_file* f, so_string s, so_int* n) {
    // Writing does not modify p, so viewing s as bytes is safe.
    return os_file_write(f, (so_bytes){(so_byte*)s.data, s.len, s.len}, n);
}

so_error* os_file_seek(os_file* f, int64_t offset, so_int whence, int64_t* abs) {
    int64_t m = 0;
    if (abs == NULL) abs = &m;
    *abs = 0;
    if (!f->open) return invalid_err(f);
    int w;
    switch (whence) {
        case io_seek_start:
            w = SEEK_SET;
            break;
        case io_seek_current:
            w = SEEK_CUR;
            break;
        case io_seek_end:
            w = SEEK_END;
            break;
        default:
            return &os_err_invalid;
    }
    int e = sys_seek(f->fd, offset, w, abs);
    if (e != 0) {
        *abs = 0;
        return map_errno(e);
    }
    return NULL;
}

so_error* os_file_sync(os_file* f) {
    if (!f->open) return invalid_err(f);
    int e = sys_sync(f->fd);
    return e != 0 ? map_errno(e) : NULL;
}

so_error* os_file_close(os_file* f) {
    if (!f->open) return invalid_err(f);
    // The descriptor is released whatever close returns, so the file is
    // marked closed before the result is checked.
    f->open = false;
    f->closed = true;
    int e = sys_close(f->fd);
    return e != 0 ? map_errno(e) : NULL;
}

static so_error* file_read(void* self, so_bytes p, so_int* n) {
    return os_file_read(self, p, n);
}

static so_error* file_write(void* self, so_bytes p, so_int* n) {
    return os_file_write(self, p, n);
}

io_reader os_file_as_reader(os_file* f) {
    return (io_reader){.self = f, .read = file_read};
}

io_writer os_file_as_writer(os_file* f) {
    return (io_writer){.self = f, .write = file_write};
}

// --- Whole files ---

so_error* os_read_file(mem_allocator* a, so_string name, so_bytes* data) {
    *data = (so_bytes){0};
    os_file f;
    so_error* err = os_open(name, &f);
    if (err != NULL) return err;
    so_bytes buf = mem_make_slice(a, so_bytes, 0, 512);
    for (;;) {
        so_int n = 0;
        err = os_file_read(&f, (so_bytes){buf.data + buf.len, buf.cap - buf.len, buf.cap - buf.len}, &n);
        buf.len += n;
        if (err != NULL) break;
        if (buf.len == buf.cap) buf = mem_grow_slice(a, buf, 1);
    }
    os_file_close(&f);
    if (err != &io_eof) {
        mem_delete_slice(a, buf);
        return err;
    }
    *data = buf;
    return NULL;
}

so_error* os_write_file(so_string name, so_bytes data, os_file_mode perm) {
    os_file f;
    so_error* err = os_open_file(name, os_o_wronly | os_o_create | os_o_trunc, perm, &f);
    if (err != NULL) return err;
    err = os_file_write(&f, data, NULL);
    so_error* close_err = os_file_close(&f);
    return err != NULL ? err : close_err;
}

// --- Paths ---

so_error* os_remove(so_string name) {
    char path[os_max_path_len + 1];
    if (!c_path(name, path)) return &os_err_invalid;
    // Try to remove it as a file, then as a directory.
    int e = sys_unlink(path);
    if (e == 0) return NULL;
    int e1 = sys_rmdir(path);
    if (e1 == 0) return NULL;
    // Both failed: figure out which error to return. Systems differ on
    // what unlink of a directory returns, but they agree that rmdir of a
    // file returns ENOTDIR, so use that to decide which error is real.
    if (e1 != ENOTDIR) e = e1;
    return map_errno(e);
}

so_error* os_rename(so_string oldpath, so_string newpath) {
    char from[os_max_path_len + 1], to[os_max_path_len + 1];
    if (!c_path(oldpath, from) || !c_path(newpath, to)) return &os_err_invalid;
    int e = sys_rename(from, to);
    return e != 0 ? map_errno(e) : NULL;
}

so_error* os_mkdir(so_string name, os_file_mode perm) {
    char path[os_max_path_len + 1];
    if (!c_path(name, path)) return &os_err_invalid;
    int e = sys_mkdir(path, perm);
    return e != 0 ? map_errno(e) : NULL;
}

// --- Temporary files ---

#if defined(_WIN32)
#define path_separator '\\'
#else
#define path_separator '/'
#endif

// is_path_separator reports whether c is a directory separator character.
static bool is_path_separator(so_byte c) {
#if defined(_WIN32)
    return c == '\\' || c == '/';
#else
    return c == '/';
#endif
}

so_string os_temp_dir(so_bytes buf) {
    so_assert(buf.len >= os_max_path_len, "os_temp_dir: buffer too small");
    return sys_temp_dir(buf);
}

// append_name appends s to the name of n bytes in buf. It returns false if
// s doesn't fit.
static bool append_name(so_bytes buf, so_int* n, so_string s) {
    if (s.len > buf.len - *n) return false;
    if (s.len > 0) memmove(buf.data + *n, s.data, (size_t)s.len);
    *n += s.len;
    return true;
}

// make_temp creates a new file (if f is not NULL) or directory (if f is
// NULL) named after dir and pattern, and stores the name in name.
static so_error* make_temp(so_bytes buf, so_string dir, so_string pattern, os_file* f, so_string* name) {
    *name = (so_string){0};
    if (f != NULL) *f = (os_file){0};

    // Split the pattern into prefix and suffix at the last '*'.
    so_int star = -1;
    for (so_int i = 0; i < pattern.len; i++) {
        if (is_path_separator(pattern.data[i])) return &os_err_invalid;
        if (pattern.data[i] == '*') star = i;
    }
    so_string prefix = pattern, suffix = {0};
    if (star >= 0) {
        prefix = (so_string){pattern.data, star};
        suffix = (so_string){pattern.data + star + 1, pattern.len - star - 1};
    }

    // Build dir + separator + prefix at the start of buf. The directory may
    // already be in buf (from os_temp_dir), so append_name moves bytes
    // with memmove.
    so_int base = 0;
    if (dir.len == 0) {
        if (buf.len < os_max_path_len) return &os_err_invalid;
        dir = os_temp_dir(buf);
        if (dir.len == 0) return &os_err_invalid;
    }
    if (!append_name(buf, &base, dir)) return &os_err_invalid;
    if (!is_path_separator(buf.data[base - 1])) {
        char sep[] = {path_separator};
        if (!append_name(buf, &base, (so_string){(const so_byte*)sep, 1})) return &os_err_invalid;
    }
    if (!append_name(buf, &base, prefix)) return &os_err_invalid;

    // Try random names until one doesn't exist yet.
    for (int i = 0; i < 10000; i++) {
        so_byte r[4];
        crand_read(so_make_slice(so_bytes, r));
        uint32_t u = (uint32_t)r[0] | (uint32_t)r[1] << 8 | (uint32_t)r[2] << 16 | (uint32_t)r[3] << 24;
        so_byte digits[10];
        so_string rnd = strconv_format_uint(so_make_slice(so_bytes, digits), u, 10);
        so_int n = base;
        if (!append_name(buf, &n, rnd) || !append_name(buf, &n, suffix)) return &os_err_invalid;
        so_string try_name = {buf.data, n};
        so_error* err = f != NULL ? os_open_file(try_name, os_o_rdwr | os_o_create | os_o_excl, 0600, f)
                                  : os_mkdir(try_name, 0700);
        if (err == &os_err_exist) continue;
        if (err == NULL) *name = try_name;
        return err;
    }
    return &os_err_exist;
}

so_error* os_create_temp(so_bytes buf, so_string dir, so_string pattern, os_file* f, so_string* name) {
    return make_temp(buf, dir, pattern, f, name);
}

so_error* os_mkdir_temp(so_bytes buf, so_string dir, so_string pattern, so_string* name) {
    return make_temp(buf, dir, pattern, NULL, name);
}

#endif  // __STDC_HOSTED__
