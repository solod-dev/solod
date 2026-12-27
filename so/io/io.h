// Package io provides basic interfaces to I/O primitives. Ported from Go's io.
//
// An interface is a struct of self plus method pointers, passed by value.
// Call its methods through the wrappers (io_reader_read). They accept NULL
// out-params and pass them to the underlying methods as non-NULL, so
// implementations don't have to check for NULL.
#pragma once

#include "so/builtin/builtin.h"

// Seek whence values.
enum {
    io_seek_start = 0,    // seek relative to the origin of the file
    io_seek_current = 1,  // seek relative to the current offset
    io_seek_end = 2,      // seek relative to the end
};

// io_default_buf_size is the size of the buffer io_copy uses.
enum { io_default_buf_size = 8 * 1024 };

// io_eof is the error returned by read when no more input is available.
// Functions should return io_eof only to signal a graceful end of input.
extern so_error io_eof;

// io_err_invalid_write means that a write returned an impossible count.
extern so_error io_err_invalid_write;

// io_err_no_progress is returned by some clients of an io_reader when
// many calls to read have failed to return any data or error, usually the
// sign of a broken io_reader implementation.
extern so_error io_err_no_progress;

// io_err_offset is returned by seek functions
// when the offset argument is invalid.
extern so_error io_err_offset;

// io_err_short_buffer means that a read required a longer buffer than
// was provided.
extern so_error io_err_short_buffer;

// io_err_short_write means that a write accepted fewer bytes than requested
// but failed to return an explicit error.
extern so_error io_err_short_write;

// io_err_unexpected_eof means that io_eof was encountered in the middle of
// reading a fixed-size block or data structure.
extern so_error io_err_unexpected_eof;

// io_err_unread is returned by unread operations
// when they can't perform for some reason.
extern so_error io_err_unread;

// io_err_whence is returned by seek functions
// when the whence argument is invalid.
extern so_error io_err_whence;

// io_reader wraps the basic read method.
//
// read reads up to p.len bytes into p. It stores the number of bytes read
// (0 <= n <= p.len) in n and returns any error encountered. At the end of
// the input it returns io_eof, possibly together with n > 0. Implementations
// must not retain p.
typedef struct io_reader {
    void* self;
    so_error* (*read)(void* self, so_bytes p, so_int* n);
} io_reader;

// io_reader_read calls r's read method. n may be NULL.
so_error* io_reader_read(io_reader r, so_bytes p, so_int* n);

// io_writer wraps the basic write method.
//
// write writes p.len bytes from p to the underlying data stream. It stores
// the number of bytes written (0 <= n <= p.len) in n and returns any error
// that caused the write to stop early. It must return an error if n < p.len.
// It must not modify the slice data, even temporarily. Implementations must
// not retain p.
typedef struct io_writer {
    void* self;
    so_error* (*write)(void* self, so_bytes p, so_int* n);
} io_writer;

// io_writer_write calls w's write method. n may be NULL.
so_error* io_writer_write(io_writer w, so_bytes p, so_int* n);

// io_write_string writes the contents of the string s to w, which accepts a
// slice of bytes. w's write method is called exactly once. n may be NULL.
so_error* io_write_string(io_writer w, so_string s, so_int* n);

// io_discard is an io_writer on which all write calls succeed
// without doing anything.
extern const io_writer io_discard;

// io_limited_reader reads from r but limits the amount of data returned to
// just n bytes. Each call to io_limited_reader_read updates n to reflect
// the new amount remaining. Read returns io_eof when n <= 0 or when the
// underlying r returns io_eof.
typedef struct io_limited_reader {
    io_reader r;  // underlying reader
    int64_t n;    // max bytes remaining
} io_limited_reader;

// io_limit_reader returns a limited reader that reads from r but stops with
// io_eof after n bytes.
io_limited_reader io_limit_reader(io_reader r, int64_t n);

// io_limited_reader_read reads up to l->n bytes from l->r into p, stores the
// number of bytes read in n (if not NULL), and decrements l->n. It returns
// io_eof without calling l->r when l->n <= 0. l->r must not report an
// invalid count.
so_error* io_limited_reader_read(io_limited_reader* l, so_bytes p, so_int* n);

// io_limited_reader_as_reader returns l as an io_reader. l must outlive the
// reader.
io_reader io_limited_reader_as_reader(io_limited_reader* l);

// io_copy copies from src to dst until either io_eof is reached on src or
// an error occurs. It stores the number of bytes copied in n (if not NULL)
// and returns the first error encountered while copying, if any.
//
// A successful copy returns NULL, not io_eof. It returns io_err_short_write
// if dst accepted fewer bytes without an error, and io_err_invalid_write if
// dst reported an impossible count. src must not report an invalid count.
//
// io_copy uses a buffer of size io_default_buf_size bytes on the stack to
// copy the data. Use io_copy_buffer to provide the buffer instead.
so_error* io_copy(io_writer dst, io_reader src, int64_t* n);

// io_copy_buffer is identical to io_copy except that it stages through the
// provided buffer rather than using a temporary one. buf must not be empty.
so_error* io_copy_buffer(io_writer dst, io_reader src, so_bytes buf, int64_t* n);

// io_read_full reads exactly buf.len bytes from r into buf. It stores the
// number of bytes read in n (if not NULL) and returns an error if fewer
// bytes were read. The error is io_eof only if no bytes were read. If io_eof
// happens after reading some but not all the bytes, io_read_full returns
// io_err_unexpected_eof. On return, n == buf.len if and only if the error
// is NULL. If r returns an error having read at least buf.len bytes, the
// error is dropped. r must not report an invalid count.
so_error* io_read_full(io_reader r, so_bytes buf, so_int* n);
