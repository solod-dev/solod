// Package io provides basic interfaces to I/O primitives. Ported from Go's
// io, with only the parts other packages need so far.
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

// io_eof is the error returned by read when no more input is available.
// Functions should return io_eof only to signal a graceful end of input.
extern so_error io_eof;

// io_err_no_progress is returned by some clients of an io_reader when
// many calls to read have failed to return any data or error, usually the
// sign of a broken io_reader implementation.
extern so_error io_err_no_progress;

// io_err_offset is returned by seek functions
// when the offset argument is invalid.
extern so_error io_err_offset;

// io_err_short_write means that a write accepted fewer bytes than requested
// but failed to return an explicit error.
extern so_error io_err_short_write;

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
