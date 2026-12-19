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

#if !__STDC_HOSTED__
#error "os: hosted environment required"
#endif

// os_max_path_len is the maximum length of a file name, in bytes.
enum { os_max_path_len = 4095 };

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

// os_file_mode represents a file's mode and permission bits. Only the
// permission bits are defined so far. On Windows, only the owner write
// bit (0200) matters: a file created without it is read-only.
typedef uint32_t os_file_mode;

// os_mode_perm is the Unix permission bits.
enum { os_mode_perm = 0777 };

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

// os_stdin, os_stdout, and os_stderr return files for the standard input,
// output, and error streams. Writes to os_stdout keep their order with the
// output of so_write_out (and so of fmt_printf).
os_file os_stdin(void);
os_file os_stdout(void);
os_file os_stderr(void);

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

// --- Paths ---

// os_mkdir creates a new directory with the specified name and permission
// bits (before umask). On Windows, perm is ignored.
so_error* os_mkdir(so_string name, os_file_mode perm);

// os_remove removes the named file or (empty) directory.
so_error* os_remove(so_string name);

// os_rename renames (moves) oldpath to newpath. If newpath already exists
// and is not a directory, it is replaced. OS-specific restrictions may
// apply when oldpath and newpath are in different directories.
so_error* os_rename(so_string oldpath, so_string newpath);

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
