// System calls: the platform layer of package os, defined in
// sys_posix.c and sys_windows.c. Internal to the package.
//
// Paths are NUL-terminated UTF-8 strings. The functions return 0 on
// success and an errno value on failure.
#pragma once

#include "so/os/os.h"

int os__sys_open(const char* path, int flag, os_file_mode perm, int* fd);
int os__sys_read(int fd, so_byte* buf, so_int len, so_int* n);
int os__sys_write(int fd, const so_byte* buf, so_int len, so_int* n);
int os__sys_seek(int fd, int64_t offset, int whence, int64_t* abs);
int os__sys_sync(int fd);
int os__sys_close(int fd);

// os__sys_remove removes the file or empty directory at path.
int os__sys_remove(const char* path);
int os__sys_rename(const char* from, const char* to);
int os__sys_mkdir(const char* path, os_file_mode perm);

// os__sys_temp_dir stores the temporary directory in buf, which holds at
// least os_max_path_len bytes. It returns an empty string on failure.
so_string os__sys_temp_dir(so_bytes buf);

// os__sys_stat fills fi (except for the name) for the file at path. It
// follows a symbolic link at path if follow is true.
int os__sys_stat(const char* path, bool follow, os_file_info* fi);

// os__sys_lookup_env writes the value of the variable named by key into
// buf and stores a view of it in value. It returns ENOENT if the variable
// is not set and ERANGE if the value doesn't fit into buf.
int os__sys_lookup_env(const char* key, so_bytes buf, so_string* value);

// os__sys_setenv sets the variable named by key, or unsets it if value is
// NULL.
int os__sys_setenv(const char* key, const char* value);

int os__sys_getpid(void);

// os__sys_getwd writes the current directory into buf, which holds at
// least os_max_path_len bytes. It returns ERANGE if it doesn't fit.
int os__sys_getwd(so_bytes buf, so_string* dir);

// os__sys_open_dir opens the directory at path and stores it in d, which is
// zero on entry.
int os__sys_open_dir(const char* path, os_dir* d);

// os__sys_read_dir reads the next entry of d into its name and type, skipping
// "." and "..". At the end of d, it sets ok to false.
int os__sys_read_dir(os_dir* d, bool* ok);
int os__sys_close_dir(os_dir* d);
