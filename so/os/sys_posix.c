// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// System calls for POSIX systems.

#if __STDC_HOSTED__ && !defined(_WIN32)

#define _FILE_OFFSET_BITS 64  // 64-bit offsets on 32-bit glibc

#include "so/os/sys.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

// posix_mode converts mode bits to POSIX mode_t bits.
static mode_t posix_mode(os_file_mode m) {
    mode_t pm = (mode_t)(m & os_mode_perm);
    if (m & os_mode_setuid) pm |= S_ISUID;
    if (m & os_mode_setgid) pm |= S_ISGID;
    if (m & os_mode_sticky) pm |= S_ISVTX;
    return pm;
}

// file_mode converts POSIX mode_t bits to mode bits.
static os_file_mode file_mode(mode_t pm) {
    os_file_mode m = (os_file_mode)(pm & 0777);
    switch (pm & S_IFMT) {
        case S_IFDIR:
            m |= os_mode_dir;
            break;
        case S_IFLNK:
            m |= os_mode_symlink;
            break;
        case S_IFIFO:
            m |= os_mode_named_pipe;
            break;
        case S_IFSOCK:
            m |= os_mode_socket;
            break;
        case S_IFBLK:
            m |= os_mode_device;
            break;
        case S_IFCHR:
            m |= os_mode_device | os_mode_char_device;
            break;
    }
    if (pm & S_ISUID) m |= os_mode_setuid;
    if (pm & S_ISGID) m |= os_mode_setgid;
    if (pm & S_ISVTX) m |= os_mode_sticky;
    return m;
}

int os__sys_open(const char* path, int flag, os_file_mode perm, int* fd) {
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
        *fd = open(path, oflag, (unsigned)posix_mode(perm));
    } while (*fd < 0 && errno == EINTR);
    return *fd < 0 ? errno : 0;
}

int os__sys_read(int fd, so_byte* buf, so_int len, so_int* n) {
    ssize_t m;
    do {
        m = read(fd, buf, (size_t)len);
    } while (m < 0 && errno == EINTR);
    *n = m < 0 ? 0 : (so_int)m;
    return m < 0 ? errno : 0;
}

int os__sys_write(int fd, const so_byte* buf, so_int len, so_int* n) {
    ssize_t m;
    do {
        m = write(fd, buf, (size_t)len);
    } while (m < 0 && errno == EINTR);
    *n = m < 0 ? 0 : (so_int)m;
    return m < 0 ? errno : 0;
}

int os__sys_seek(int fd, int64_t offset, int whence, int64_t* abs) {
    off_t off = lseek(fd, (off_t)offset, whence);
    *abs = (int64_t)off;
    return off < 0 ? errno : 0;
}

int os__sys_sync(int fd) {
    int r;
    do {
        r = fsync(fd);
    } while (r != 0 && errno == EINTR);
    return r != 0 ? errno : 0;
}

int os__sys_close(int fd) {
    // Don't retry on EINTR: the descriptor may be gone already.
    return close(fd) != 0 ? errno : 0;
}

int os__sys_remove(const char* path) {
    // Try to remove it as a file, then as a directory.
    if (unlink(path) == 0) return 0;
    int e = errno;
    if (rmdir(path) == 0) return 0;
    int e1 = errno;
    // Both failed: figure out which error to return. Systems differ on
    // what unlink of a directory returns, but they agree that rmdir of a
    // file returns ENOTDIR, so use that to decide which error is real.
    return e1 != ENOTDIR ? e1 : e;
}

int os__sys_rename(const char* from, const char* to) {
    return rename(from, to) != 0 ? errno : 0;
}

int os__sys_mkdir(const char* path, os_file_mode perm) {
    return mkdir(path, posix_mode(perm)) != 0 ? errno : 0;
}

so_string os__sys_temp_dir(so_bytes buf) {
    const char* dir = getenv("TMPDIR");
    if (dir == NULL || dir[0] == '\0') dir = "/tmp";
    size_t n = strlen(dir);
    if (n > os_max_path_len) return (so_string){0};
    memcpy(buf.data, dir, n);
    return (so_string){buf.data, (so_int)n};
}

int os__sys_stat(const char* path, bool follow, os_file_info* fi) {
    struct stat st;
    if ((follow ? stat(path, &st) : lstat(path, &st)) != 0) return errno;
    fi->size = (int64_t)st.st_size;
    fi->mode = file_mode(st.st_mode);
#if defined(__APPLE__)
    fi->mod_time = time_unix((int64_t)st.st_mtimespec.tv_sec, (int64_t)st.st_mtimespec.tv_nsec);
#else
    fi->mod_time = time_unix((int64_t)st.st_mtim.tv_sec, (int64_t)st.st_mtim.tv_nsec);
#endif
    fi->dev = (uint64_t)st.st_dev;
    fi->ino = (uint64_t)st.st_ino;
    return 0;
}

int os__sys_lookup_env(const char* key, so_bytes buf, so_string* value) {
    const char* v = getenv(key);
    if (v == NULL) return ENOENT;
    size_t n = strlen(v);
    if (n > (size_t)buf.len) return ERANGE;
    if (n > 0) memcpy(buf.data, v, n);
    *value = (so_string){buf.data, (so_int)n};
    return 0;
}

int os__sys_setenv(const char* key, const char* value) {
    int r = value != NULL ? setenv(key, value, 1) : unsetenv(key);
    return r != 0 ? errno : 0;
}

int os__sys_getpid(void) {
    return (int)getpid();
}

int os__sys_getwd(so_bytes buf, so_string* dir) {
    char cdir[os_max_path_len + 1];
    if (getcwd(cdir, sizeof(cdir)) == NULL) return errno;
    size_t n = strlen(cdir);
    memcpy(buf.data, cdir, n);
    *dir = (so_string){buf.data, (so_int)n};
    return 0;
}

int os__sys_open_dir(const char* path, os_dir* d) {
    DIR* dir = opendir(path);
    if (dir == NULL) return errno;
    d->handle = dir;
    return 0;
}

// dirent_type returns the type bits for the d_type of a directory entry,
// and false if it is unknown.
static bool dirent_type(unsigned char t, os_file_mode* m) {
    switch (t) {
        case DT_REG:
            *m = 0;
            return true;
        case DT_DIR:
            *m = os_mode_dir;
            return true;
        case DT_LNK:
            *m = os_mode_symlink;
            return true;
        case DT_FIFO:
            *m = os_mode_named_pipe;
            return true;
        case DT_SOCK:
            *m = os_mode_socket;
            return true;
        case DT_BLK:
            *m = os_mode_device;
            return true;
        case DT_CHR:
            *m = os_mode_device | os_mode_char_device;
            return true;
        default:
            return false;
    }
}

int os__sys_read_dir(os_dir* d, bool* ok) {
    DIR* dir = d->handle;
    *ok = false;
    for (;;) {
        errno = 0;
        struct dirent* ent = readdir(dir);
        if (ent == NULL) return errno;
        const char* name = ent->d_name;
        if (name[0] == '.' && (name[1] == '\0' || (name[1] == '.' && name[2] == '\0'))) continue;
        if (!dirent_type(ent->d_type, &d->type)) {
            // Some file systems don't report the type: ask for it.
            struct stat st;
            if (fstatat(dirfd(dir), name, &st, AT_SYMLINK_NOFOLLOW) != 0) {
                // The file was removed since the directory was read.
                if (errno == ENOENT) continue;
                return errno;
            }
            d->type = file_mode(st.st_mode) & os_mode_type;
        }
        size_t n = strlen(name);
        if (n > os_max_name_len) return ENAMETOOLONG;
        memcpy(d->name, name, n);
        d->name_len = (so_int)n;
        *ok = true;
        return 0;
    }
}

int os__sys_close_dir(os_dir* d) {
    return closedir(d->handle) != 0 ? errno : 0;
}

#endif  // __STDC_HOSTED__ && !_WIN32
