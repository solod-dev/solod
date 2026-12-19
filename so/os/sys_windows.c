// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// System calls for Windows.

#if __STDC_HOSTED__ && defined(_WIN32)

#include "so/os/sys.h"

#include <direct.h>
#include <errno.h>
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#include <wchar.h>
#include <windows.h>

// wide_path converts the UTF-8 path to UTF-16 in buf. It returns false if
// path is not valid UTF-8 or does not fit.
static bool wide_path(const char* path, wchar_t buf[os_max_path_len + 1]) {
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, buf, os_max_path_len + 1) != 0;
}

int os__sys_open(const char* path, int flag, os_file_mode perm, int* fd) {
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

int os__sys_read(int fd, so_byte* buf, so_int len, so_int* n) {
    int m = _read(fd, buf, (unsigned)len);
    *n = m < 0 ? 0 : m;
    return m < 0 ? errno : 0;
}

int os__sys_write(int fd, const so_byte* buf, so_int len, so_int* n) {
    int m = _write(fd, buf, (unsigned)len);
    *n = m < 0 ? 0 : m;
    return m < 0 ? errno : 0;
}

int os__sys_seek(int fd, int64_t offset, int whence, int64_t* abs) {
    *abs = _lseeki64(fd, offset, whence);
    return *abs < 0 ? errno : 0;
}

int os__sys_sync(int fd) {
    return _commit(fd) != 0 ? errno : 0;
}

int os__sys_close(int fd) {
    return _close(fd) != 0 ? errno : 0;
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
        case ERROR_DIRECTORY:
            return ENOTDIR;
        case ERROR_INVALID_NAME:
        case ERROR_INVALID_PARAMETER:
        case ERROR_FILENAME_EXCED_RANGE:
            return EINVAL;
        default:
            return EIO;
    }
}

int os__sys_remove(const char* path) {
    wchar_t wpath[os_max_path_len + 1];
    if (!wide_path(path, wpath)) return EINVAL;
    // Try to remove it as a file, then as a directory.
    if (DeleteFileW(wpath)) return 0;
    DWORD e = GetLastError();
    if (RemoveDirectoryW(wpath)) return 0;
    DWORD e1 = GetLastError();
    // Both failed: figure out which error to return.
    if (e1 != e) {
        DWORD attrs = GetFileAttributesW(wpath);
        if (attrs == INVALID_FILE_ATTRIBUTES) {
            e = GetLastError();
        } else if (attrs & FILE_ATTRIBUTE_DIRECTORY) {
            e = e1;
        } else if (attrs & FILE_ATTRIBUTE_READONLY) {
            // A read-only file can't be deleted: clear the attribute first.
            if (SetFileAttributesW(wpath, attrs & ~(DWORD)FILE_ATTRIBUTE_READONLY)) {
                if (DeleteFileW(wpath)) return 0;
                e = GetLastError();
            }
        }
    }
    return win_errno(e);
}

int os__sys_rename(const char* from, const char* to) {
    wchar_t wfrom[os_max_path_len + 1], wto[os_max_path_len + 1];
    if (!wide_path(from, wfrom) || !wide_path(to, wto)) return EINVAL;
    // Unlike _wrename, MoveFileExW replaces an existing file, as on POSIX.
    return MoveFileExW(wfrom, wto, MOVEFILE_REPLACE_EXISTING) ? 0 : win_errno(GetLastError());
}

int os__sys_mkdir(const char* path, os_file_mode perm) {
    wchar_t wpath[os_max_path_len + 1];
    if (!wide_path(path, wpath)) return EINVAL;
    return _wmkdir(wpath) != 0 ? errno : 0;
}

so_string os__sys_temp_dir(so_bytes buf) {
    wchar_t wdir[os_max_path_len + 1];
    DWORD n = GetTempPathW(so_countof(wdir), wdir);
    if (n == 0 || n >= so_countof(wdir)) return (so_string){0};
    // Drop the trailing backslash, but keep the root of a drive (C:\).
    if (!(n == 3 && wdir[1] == L':') && wdir[n - 1] == L'\\') n--;
    int m = WideCharToMultiByte(CP_UTF8, 0, wdir, (int)n, (char*)buf.data, os_max_path_len, NULL, NULL);
    if (m <= 0) return (so_string){0};
    return (so_string){buf.data, m};
}

// filetime_time converts a Windows file time (100-nanosecond intervals
// since January 1, 1601 UTC) to a time.
static time_time filetime_time(FILETIME ft) {
    int64_t t = (int64_t)(((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime);
    t -= 116444736000000000;  // from 1601 to 1970
    return time_unix(t / 10000000, t % 10000000 * 100);
}

int os__sys_stat(const char* path, bool follow, os_file_info* fi) {
    wchar_t wpath[os_max_path_len + 1];
    if (!wide_path(path, wpath)) return EINVAL;
    // Backup semantics are needed to open directories.
    DWORD flags = FILE_FLAG_BACKUP_SEMANTICS | (follow ? 0 : FILE_FLAG_OPEN_REPARSE_POINT);
    DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
    HANDLE h = CreateFileW(wpath, FILE_READ_ATTRIBUTES, share, NULL, OPEN_EXISTING, flags, NULL);
    if (h == INVALID_HANDLE_VALUE) return win_errno(GetLastError());
    BY_HANDLE_FILE_INFORMATION info;
    if (!GetFileInformationByHandle(h, &info)) {
        int e = win_errno(GetLastError());
        CloseHandle(h);
        return e;
    }
    DWORD type = GetFileType(h);
    DWORD tag = 0;
    if (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {
        FILE_ATTRIBUTE_TAG_INFO ti;
        if (GetFileInformationByHandleEx(h, FileAttributeTagInfo, &ti, sizeof(ti))) tag = ti.ReparseTag;
    }
    CloseHandle(h);

    os_file_mode m = (info.dwFileAttributes & FILE_ATTRIBUTE_READONLY) ? 0444 : 0666;
    // Windows reports the directory attribute for links to directories,
    // but, as on POSIX, a link is not a directory. The same goes for other
    // name surrogates, such as mount points.
    bool surrogate = (tag & 0x20000000) != 0;
    if (!surrogate) {
        if (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) m |= os_mode_dir | 0111;
        if (type == FILE_TYPE_PIPE) m |= os_mode_named_pipe;
        if (type == FILE_TYPE_CHAR) m |= os_mode_device | os_mode_char_device;
    }
    if (tag == IO_REPARSE_TAG_SYMLINK) {
        m |= os_mode_symlink;
    } else if (surrogate) {
        m |= os_mode_irregular;
    }

    fi->size = (int64_t)(((uint64_t)info.nFileSizeHigh << 32) | info.nFileSizeLow);
    fi->mode = m;
    fi->mod_time = filetime_time(info.ftLastWriteTime);
    fi->dev = info.dwVolumeSerialNumber;
    fi->ino = ((uint64_t)info.nFileIndexHigh << 32) | info.nFileIndexLow;
    return 0;
}

#endif  // __STDC_HOSTED__ && _WIN32
