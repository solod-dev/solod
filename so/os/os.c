// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#if __STDC_HOSTED__

#include "so/os/os.h"
#include "so/crand/crand.h"
#include "so/os/sys.h"
#include "so/strconv/strconv.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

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

// c_string copies s into buf as a NUL-terminated string. It returns false
// if s is longer than max or contains a NUL byte.
static bool c_string(so_string s, char* buf, so_int max) {
    if (s.len > max) return false;
    if (s.len > 0 && memchr(s.data, 0, (size_t)s.len) != NULL) return false;
    if (s.len > 0) memcpy(buf, s.data, (size_t)s.len);
    buf[s.len] = '\0';
    return true;
}

// c_path copies name into buf as a NUL-terminated string. It returns false
// if name is too long or contains a NUL byte.
static bool c_path(so_string name, char buf[os_max_path_len + 1]) {
    return c_string(name, buf, os_max_path_len);
}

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
    int e = os__sys_open(path, flag, perm, &fd);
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
    int e = os__sys_read(f->fd, p.data, len, n);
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
        int e = os__sys_write(f->fd, p.data + *n, len, &nw);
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
    int e = os__sys_seek(f->fd, offset, w, abs);
    if (e != 0) {
        *abs = 0;
        return map_errno(e);
    }
    return NULL;
}

so_error* os_file_sync(os_file* f) {
    if (!f->open) return invalid_err(f);
    int e = os__sys_sync(f->fd);
    return e != 0 ? map_errno(e) : NULL;
}

so_error* os_file_close(os_file* f) {
    if (!f->open) return invalid_err(f);
    // The descriptor is released whatever close returns, so the file is
    // marked closed before the result is checked.
    f->open = false;
    f->closed = true;
    int e = os__sys_close(f->fd);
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

// --- File info ---

// base_name returns the last element of name. Trailing separators are
// removed first.
static so_string base_name(so_string name) {
#if defined(_WIN32)
    // Remove the drive letter.
    if (name.len == 2 && name.data[1] == ':') return so_str(".");
    if (name.len > 2 && name.data[1] == ':') name = so_string_slice(name, 2, name.len);
#endif
    so_int i = name.len - 1;
    // Remove trailing separators.
    for (; i > 0 && is_path_separator(name.data[i]); i--) name.len = i;
    // Remove the leading directory name.
    for (i--; i >= 0; i--) {
        if (is_path_separator(name.data[i])) return so_string_slice(name, i + 1, name.len);
    }
    return name;
}

static so_error* stat_file(so_string name, bool follow, os_file_info* fi) {
    *fi = (os_file_info){0};
    char path[os_max_path_len + 1];
    if (!c_path(name, path)) return &os_err_invalid;
    int e = os__sys_stat(path, follow, fi);
    if (e != 0) {
        *fi = (os_file_info){0};
        return map_errno(e);
    }
    fi->name = base_name(name);
    return NULL;
}

so_error* os_stat(so_string name, os_file_info* fi) {
    return stat_file(name, true, fi);
}

so_error* os_lstat(so_string name, os_file_info* fi) {
    return stat_file(name, false, fi);
}

bool os_same_file(os_file_info fi1, os_file_info fi2) {
    return fi1.dev == fi2.dev && fi1.ino == fi2.ino;
}

// --- Directories ---

so_error* os_open_dir(so_string name, os_dir* d) {
    *d = (os_dir){0};
    char path[os_max_path_len + 1];
    if (!c_path(name, path)) return &os_err_invalid;
    int e = os__sys_open_dir(path, d);
    if (e != 0) {
        *d = (os_dir){0};
        return map_errno(e);
    }
    d->open = true;
    return NULL;
}

bool os_dir_next(os_dir* d, os_dir_entry* e) {
    *e = (os_dir_entry){0};
    if (!d->open) {
        d->err = d->closed ? &os_err_closed : &os_err_invalid;
        return false;
    }
    if (d->done) return false;
    bool ok = false;
    int err = os__sys_read_dir(d, &ok);
    if (err != 0 || !ok) {
        d->done = true;
        if (err != 0) d->err = map_errno(err);
        return false;
    }
    e->name = (so_string){d->name, d->name_len};
    e->type = d->type;
    return true;
}

so_error* os_dir_err(const os_dir* d) {
    return d->err;
}

so_error* os_dir_close(os_dir* d) {
    if (!d->open) return d->closed ? &os_err_closed : &os_err_invalid;
    d->open = false;
    d->closed = true;
    int e = os__sys_close_dir(d);
    return e != 0 ? map_errno(e) : NULL;
}

// --- Paths ---

so_error* os_mkdir(so_string name, os_file_mode perm) {
    char path[os_max_path_len + 1];
    if (!c_path(name, path)) return &os_err_invalid;
    int e = os__sys_mkdir(path, perm);
    return e != 0 ? map_errno(e) : NULL;
}

so_error* os_remove(so_string name) {
    char path[os_max_path_len + 1];
    if (!c_path(name, path)) return &os_err_invalid;
    int e = os__sys_remove(path);
    return e != 0 ? map_errno(e) : NULL;
}

so_error* os_rename(so_string oldpath, so_string newpath) {
    char from[os_max_path_len + 1], to[os_max_path_len + 1];
    if (!c_path(oldpath, from) || !c_path(newpath, to)) return &os_err_invalid;
    // POSIX rename replaces an empty directory, and Windows fails with
    // access denied. Refuse to rename onto a directory everywhere, as Go
    // does on Unix.
    os_file_info nfi, ofi;
    if (os_lstat(newpath, &nfi) == NULL && os_file_mode_is_dir(nfi.mode)) {
        so_error* err = os_lstat(oldpath, &ofi);
        if (err != NULL) return err;
        // Different names for the same file mean a case-only rename on a
        // case-insensitive file system, which is fine.
        if (so_string_eq(oldpath, newpath) || !os_same_file(nfi, ofi)) return &os_err_exist;
    }
    int e = os__sys_rename(from, to);
    return e != 0 ? map_errno(e) : NULL;
}

// --- Environment ---

// env_key copies key into buf as a NUL-terminated string. It returns false
// if key is not a valid name for a variable.
static bool env_key(so_string key, char buf[os_max_path_len + 1]) {
    if (key.len == 0 || memchr(key.data, '=', (size_t)key.len) != NULL) return false;
    return c_string(key, buf, os_max_path_len);
}

so_error* os_lookup_env(so_bytes buf, so_string key, so_string* value) {
    *value = (so_string){0};
    char ckey[os_max_path_len + 1];
    // No variable has an invalid name.
    if (!env_key(key, ckey)) return &os_err_not_exist;
    int e = os__sys_lookup_env(ckey, buf, value);
    if (e == 0) return NULL;
    *value = (so_string){0};
    return e == ERANGE ? &io_err_short_buffer : map_errno(e);
}

so_string os_getenv(so_bytes buf, so_string key) {
    so_string value;
    os_lookup_env(buf, key, &value);
    return value;
}

so_error* os_setenv(so_string key, so_string value) {
    char ckey[os_max_path_len + 1];
    static char cvalue[os_max_env_len + 1];  // too large for the stack
    if (!env_key(key, ckey) || !c_string(value, cvalue, os_max_env_len)) return &os_err_invalid;
    int e = os__sys_setenv(ckey, cvalue);
    return e != 0 ? map_errno(e) : NULL;
}

so_error* os_unsetenv(so_string key) {
    char ckey[os_max_path_len + 1];
    if (!env_key(key, ckey)) return &os_err_invalid;
    int e = os__sys_setenv(ckey, NULL);
    return e != 0 ? map_errno(e) : NULL;
}

// --- Process ---

so_strings os_args(mem_allocator* a, int argc, char** argv) {
    so_strings args = mem_make_slice(a, so_strings, argc, argc);
    for (int i = 0; i < argc; i++) args.data[i] = (so_string){(const so_byte*)argv[i], (so_int)strlen(argv[i])};
    return args;
}

int os_getpid(void) {
    return os__sys_getpid();
}

so_error* os_getwd(so_bytes buf, so_string* dir) {
    so_assert(buf.len >= os_max_path_len, "os_getwd: buffer too small");
    *dir = (so_string){0};
    int e = os__sys_getwd(buf, dir);
    if (e == 0) return NULL;
    *dir = (so_string){0};
    return e == ERANGE ? &os_err_invalid : map_errno(e);
}

_Noreturn void os_exit(int code) {
    exit(code);
}

// --- Temporary files ---

so_string os_temp_dir(so_bytes buf) {
    so_assert(buf.len >= os_max_path_len, "os_temp_dir: buffer too small");
    return os__sys_temp_dir(buf);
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
