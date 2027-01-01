// Package os provides a platform-independent interface to operating system
// functionality. It needs a hosted environment (POSIX or Windows). Ported from Go's os.
//
// Files are unbuffered: each read or write is a system call. Wrap a file
// in a bufio reader or writer for many small reads or writes.
//
// File names are UTF-8 strings. A name that contains a NUL byte or is
// longer than os_max_path_len bytes gives os_err_invalid.
#pragma once

#include "so/builtin/builtin.h"
#include "so/io/io.h"
#include "so/mem/mem.h"
#include "so/time/time.h"

#if !__STDC_HOSTED__
#error "os: hosted environment required"
#endif

// os_max_path_len is the maximum length of a file name, in bytes.
enum { os_max_path_len = 4095 };

// os_max_name_len is the maximum length of one element of a file name, in
// bytes: 255 on POSIX systems, while 255 UTF-16 code units on Windows take
// up to 765 bytes in UTF-8.
enum { os_max_name_len = 765 };

// --- Errors ---

// Errors returned by the functions of the package. An operating system
// error with no matching sentinel gives os_err_io.
extern so_error os_err_closed;      // file already closed
extern so_error os_err_exist;       // file already exists
extern so_error os_err_invalid;     // invalid argument
extern so_error os_err_is_dir;      // is a directory
extern so_error os_err_not_dir;     // not a directory
extern so_error os_err_not_exist;   // file does not exist
extern so_error os_err_permission;  // permission denied
extern so_error os_err_io;          // any other error

// --- File modes ---

// os_file_mode represents a file's mode and permission bits. The bits have
// the same definition on all systems, so that information about files can
// be moved from one system to another portably. The type bits are the most
// significant bits; the low 9 bits are the Unix permissions.
//
// On Windows, only the owner write bit (0200) matters when creating a
// file: a file created without it is read-only. os_stat reports 0444 for
// read-only files and 0666 for others, plus 0111 for directories.
typedef uint32_t os_file_mode;

#define os_mode_dir ((os_file_mode)1 << 31)          // d: is a directory
#define os_mode_symlink ((os_file_mode)1 << 30)      // L: symbolic link
#define os_mode_named_pipe ((os_file_mode)1 << 29)   // p: named pipe (FIFO)
#define os_mode_socket ((os_file_mode)1 << 28)       // S: Unix domain socket
#define os_mode_device ((os_file_mode)1 << 27)       // D: device file
#define os_mode_char_device ((os_file_mode)1 << 26)  // c: Unix character device, when os_mode_device is set
#define os_mode_setuid ((os_file_mode)1 << 25)       // u: setuid
#define os_mode_setgid ((os_file_mode)1 << 24)       // g: setgid
#define os_mode_sticky ((os_file_mode)1 << 23)       // t: sticky
#define os_mode_irregular ((os_file_mode)1 << 22)    // ?: non-regular file; nothing else is known about this file

// os_mode_type is the mask for the type bits. For regular files, none
// will be set.
#define os_mode_type \
    (os_mode_dir | os_mode_symlink | os_mode_named_pipe | os_mode_socket | os_mode_device | os_mode_char_device | \
     os_mode_irregular)

// os_mode_perm is the Unix permission bits.
#define os_mode_perm ((os_file_mode)0777)

// os_file_mode_is_dir reports whether m describes a directory.
static inline bool os_file_mode_is_dir(os_file_mode m) {
    return (m & os_mode_dir) != 0;
}

// os_file_mode_is_regular reports whether m describes a regular file.
static inline bool os_file_mode_is_regular(os_file_mode m) {
    return (m & os_mode_type) == 0;
}

// os_file_mode_perm returns the Unix permission bits in m.
static inline os_file_mode os_file_mode_perm(os_file_mode m) {
    return m & os_mode_perm;
}

// --- Open flags ---

// Flags to os_open_file. Exactly one of os_o_rdonly, os_o_wronly, or
// os_o_rdwr must be specified. The remaining values may be or'ed in to
// control behavior.
enum {
    os_o_rdonly = 0x00,  // open the file read-only
    os_o_wronly = 0x01,  // open the file write-only
    os_o_rdwr = 0x02,    // open the file read-write
    os_o_append = 0x08,  // append data to the file when writing
    os_o_create = 0x10,  // create a new file if none exists
    os_o_excl = 0x20,    // used with os_o_create, file must not exist
    os_o_trunc = 0x40,   // truncate regular writable file when opened
};

// --- Files ---

// os_file represents an open file descriptor. The zero os_file is not
// open: its functions return os_err_invalid. After os_file_close, they
// return os_err_closed.
typedef struct os_file {
    int fd;
    bool open;
    bool closed;
} os_file;

// os_open opens the named file for reading and stores it in f.
// The file has mode os_o_rdonly.
so_error* os_open(so_string name, os_file* f);

// os_create creates or truncates the named file and stores it in f. If the
// file does not exist, it is created with mode 0666 (before umask). The
// file has mode os_o_rdwr. The directory containing the file must exist.
so_error* os_create(so_string name, os_file* f);

// os_open_file is the generalized open call; most users will use os_open
// or os_create instead. It opens the named file with the specified flags
// (os_o_rdonly etc.) and stores it in f. If the file does not exist and
// the os_o_create flag is passed, it is created with mode perm (before
// umask); the containing directory must exist.
so_error* os_open_file(so_string name, int flag, os_file_mode perm, os_file* f);

// os_stdin, os_stdout, and os_stderr are open files pointing to the standard
// input, output, and error streams. Writes to os_stdout keep their order with
// the output of so_write_out (and so of fmt_printf).
extern os_file os_stdin;
extern os_file os_stdout;
extern os_file os_stderr;

// os_stdin_reader, os_stdout_writer, and os_stderr_writer are io_reader and
// io_writer views of the standard streams.
extern const io_reader os_stdin_reader;
extern const io_writer os_stdout_writer;
extern const io_writer os_stderr_writer;

// os_file_read reads up to p.len bytes from f into p. It stores the
// number of bytes read in n (if not NULL) and returns any error
// encountered. At end of file, it returns io_eof with n == 0.
so_error* os_file_read(os_file* f, so_bytes p, so_int* n);

// os_file_write writes p.len bytes from p to f. It stores the number of
// bytes written in n (if not NULL) and returns an error if n < p.len.
so_error* os_file_write(os_file* f, so_bytes p, so_int* n);

// os_file_write_string is like os_file_write, but writes the contents of
// the string s.
so_error* os_file_write_string(os_file* f, so_string s, so_int* n);

// os_file_seek sets the offset for the next read or write on f to offset,
// interpreted according to whence (io_seek_start, io_seek_current, or
// io_seek_end), and stores the new offset in abs (if not NULL). The
// behavior of seek on a file opened with os_o_append is not specified.
so_error* os_file_seek(os_file* f, int64_t offset, so_int whence, int64_t* abs);

// os_file_sync commits the current contents of the file to stable storage.
so_error* os_file_sync(os_file* f);

// os_file_close closes the file, rendering it unusable for I/O. It returns
// os_err_closed if it has already been called.
so_error* os_file_close(os_file* f);

// os_file_as_reader returns f as an io_reader. f must outlive the reader.
io_reader os_file_as_reader(os_file* f);

// os_file_as_writer returns f as an io_writer. f must outlive the writer.
io_writer os_file_as_writer(os_file* f);

// --- Whole files ---

// os_read_file reads the named file and stores its contents in data.
// A successful call returns NULL, not io_eof. On success, data is
// allocated with a and the caller owns it (free with mem_delete_slice).
// On error, data is empty and nothing stays allocated.
so_error* os_read_file(mem_allocator* a, so_string name, so_bytes* data);

// os_write_file writes data to the named file, creating it if necessary.
// If the file does not exist, it is created with permissions perm (before
// umask); otherwise it is truncated before writing, without changing
// permissions. A failure mid-operation can leave the file partially
// written.
so_error* os_write_file(so_string name, so_bytes data, os_file_mode perm);

// --- File info ---

// os_file_info describes a file and is returned by os_stat and os_lstat.
typedef struct os_file_info {
    so_string name;      // base name of the file, a view into the name passed to os_stat
    int64_t size;        // length in bytes for regular files; system-dependent for others
    os_file_mode mode;   // file mode bits
    time_time mod_time;  // modification time
    uint64_t dev, ino;   // device and file number (volume and file index on Windows)
} os_file_info;

// os_stat stores information about the named file in fi. If the file is
// a symbolic link, fi describes the file it points to.
so_error* os_stat(so_string name, os_file_info* fi);

// os_lstat is like os_stat, but if the file is a symbolic link, fi
// describes the link itself. os_lstat makes no attempt to follow the link.
so_error* os_lstat(so_string name, os_file_info* fi);

// os_same_file reports whether fi1 and fi2 describe the same file. For
// example, on Unix this means that the device and inode fields of the two
// underlying structures are identical.
bool os_same_file(os_file_info fi1, os_file_info fi2);

// --- Directories ---

// os_dir_entry is an entry read from a directory.
typedef struct os_dir_entry {
    so_string name;     // base name of the entry, a view valid until the next os_dir_next
    os_file_mode type;  // type bits of the entry (os_mode_type)
} os_dir_entry;

// os_dir is an open directory being read. The zero os_dir is not open:
// os_dir_next returns false with os_err_invalid, and os_dir_close returns
// os_err_invalid. After os_dir_close, they give os_err_closed.
//
// Its fields are private. Do not copy an os_dir that is in use.
typedef struct os_dir {
    void* handle;                   // DIR* on POSIX, search HANDLE on Windows
    bool open;                      // os_open_dir succeeded
    bool closed;                    // os_dir_close was called
    bool done;                      // os_dir_next has finished
    bool pending;                   // name holds an entry not returned yet (Windows)
    so_error* err;                  // sticky error
    os_file_mode type;              // type of the entry in name
    so_int name_len;                // length of the entry in name
    so_byte name[os_max_name_len];  // name of the last entry read
} os_dir;

// os_open_dir opens the named directory for reading and stores it in d.
// If name is not a directory, it returns os_err_not_dir.
so_error* os_open_dir(so_string name, os_dir* d);

// os_dir_next reads the next entry of d into e and returns true. It returns
// false when there are no more entries, either by reaching the end of the
// directory or an error. After it returns false, os_dir_err returns the
// error, if any.
//
// The entries come in the order of the directory, which is not sorted.
// The "." and ".." entries are skipped. A file added to or removed from
// the directory while it is being read may or may not be returned.
bool os_dir_next(os_dir* d, os_dir_entry* e);

// os_dir_err returns the error that stopped os_dir_next, or NULL if it
// reached the end of the directory or has not stopped yet.
so_error* os_dir_err(const os_dir* d);

// os_dir_close closes the directory d.
so_error* os_dir_close(os_dir* d);

// --- Paths ---

// os_mkdir creates a new directory with the specified name and permission
// bits (before umask). On Windows, perm is ignored.
so_error* os_mkdir(so_string name, os_file_mode perm);

// os_remove removes the named file or (empty) directory.
so_error* os_remove(so_string name);

// os_rename renames (moves) oldpath to newpath. If newpath already exists
// and is not a directory, it is replaced; if it is a directory, os_rename
// returns os_err_exist. OS-specific restrictions may apply when oldpath and
// newpath are in different directories.
so_error* os_rename(so_string oldpath, so_string newpath);

// --- Environment ---

// os_max_env_len is the maximum length of a value os_setenv accepts, in
// bytes. Windows limits the values of environment variables to 32767
// UTF-16 code units, including the terminating NUL.
enum { os_max_env_len = 32766 };

// os_lookup_env writes the value of the environment variable named by the
// key into buf and stores a view of it in value. It returns NULL if the
// variable is set (the value may be empty), os_err_not_exist if it is not
// set, and io_err_short_buffer if the value doesn't fit into buf.
//
// The environment is shared by the whole process: don't change it while
// other threads use it.
so_error* os_lookup_env(so_bytes buf, so_string key, so_string* value);

// os_getenv is like os_lookup_env, but returns the value. It returns an
// empty string if the variable is not set or its value doesn't fit into
// buf. Use os_lookup_env to tell these cases apart.
so_string os_getenv(so_bytes buf, so_string key);

// os_setenv sets the value of the environment variable named by the key.
// A key that is empty or contains '=' gives os_err_invalid, as does a
// value longer than os_max_env_len.
so_error* os_setenv(so_string key, so_string value);

// os_unsetenv unsets a single environment variable. Unsetting a variable
// that is not set is not an error.
so_error* os_unsetenv(so_string key);

// --- Process ---

// os_args returns the command-line arguments from main's argc and argv,
// starting with the program name. The strings are views of argv.
// The slice is allocated with a; the caller owns it.
//
// On Windows, argv holds the arguments in the process code page, which is
// UTF-8 only if the program declares it in its manifest.
so_strings os_args(mem_allocator* a, int argc, char** argv);

// os_getpid returns the process id of the caller.
int os_getpid(void);

// os_getwd writes the absolute name of the current working directory
// into buf and stores a view of it in dir. buf.len must be at least
// os_max_path_len. If the directory is longer than that, it returns
// os_err_invalid.
so_error* os_getwd(so_bytes buf, so_string* dir);

// os_exit causes the current program to exit with the given status code.
// Conventionally, code zero indicates success, non-zero an error. Like C's
// exit, it runs the atexit functions and flushes C streams. Files opened
// with os are unbuffered and need no flushing.
_Noreturn void os_exit(int code);

// --- Temporary files ---

// os_temp_dir writes the default directory for temporary files into buf
// and returns a view of it. buf.len must be at least os_max_path_len.
//
// On Unix systems, it returns $TMPDIR if non-empty, else /tmp. On Windows,
// it uses GetTempPath. The directory is neither guaranteed to exist nor
// to have accessible permissions. It returns an empty string if the
// directory can't be determined or is longer than os_max_path_len.
so_string os_temp_dir(so_bytes buf);

// os_create_temp creates a new temporary file in the directory dir, opens
// it for reading and writing, and stores it in f. It writes the file name
// into buf and stores a view of it in name. The name is pattern with a
// random string in place of the last '*' (or appended to pattern if it
// has no '*'). If dir is empty, it uses os_temp_dir(buf); dir may be a
// view into buf. The file is created with mode 0600 (before umask). The
// caller removes the file when it is no longer needed.
//
// It returns os_err_invalid if pattern contains a path separator or if
// the name doesn't fit into buf (buf.len of os_max_path_len is always
// enough for a valid name).
so_error* os_create_temp(so_bytes buf, so_string dir, so_string pattern, os_file* f, so_string* name);

// os_mkdir_temp is like os_create_temp, but creates a new temporary
// directory with mode 0700 (before umask) instead of a file.
so_error* os_mkdir_temp(so_bytes buf, so_string dir, so_string pattern, so_string* name);
