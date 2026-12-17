// Package bufio implements buffered I/O. It wraps an io_reader or io_writer,
// creating another object (bufio_reader or bufio_writer) that also
// implements the interface but provides buffering and some help for textual
// I/O. Ported from Go's bufio.
//
// A buffered object either allocates its buffer with an allocator
// (bufio_new_reader) and frees it on bufio_reader_free, or uses a buffer
// provided by the caller (bufio_fixed_reader) and never allocates.
//
// Views returned by peek and read_slice point into the internal buffer and
// stay valid only until the next read.
#pragma once

#include "so/builtin/builtin.h"
#include "so/io/io.h"
#include "so/mem/mem.h"

enum {
    bufio_default_buf_size = 4096,  // buffer size of bufio_new_reader
    bufio_min_read_buf_size = 16,   // smallest reader buffer
};

// bufio_err_invalid_unread_byte is returned by bufio_reader_unread_byte
// when there is no byte to unread.
extern so_error bufio_err_invalid_unread_byte;

// bufio_err_invalid_unread_rune is returned by bufio_reader_unread_rune
// when the previous operation was not a bufio_reader_read_rune.
extern so_error bufio_err_invalid_unread_rune;

// bufio_err_buffer_full is returned when a request doesn't fit in the
// buffer.
extern so_error bufio_err_buffer_full;

// bufio_err_negative_count is returned for a negative count argument.
extern so_error bufio_err_negative_count;

// --- Reader ---

// bufio_reader implements buffering for an io_reader. Its fields are
// private. Do not copy a reader that is in use.
typedef struct bufio_reader {
    mem_allocator* a;       // NULL for a fixed reader
    so_bytes buf;           // buffer, buf.len == buf.cap
    io_reader rd;           // reader provided by the client
    so_int r, w;            // buf read and write positions
    so_error* err;          // pending error from rd
    so_int last_byte;       // last byte read for unread_byte; -1 means invalid
    so_int last_rune_size;  // size of last rune read for unread_rune; -1 means invalid
} bufio_reader;

// bufio_new_reader returns a reader whose buffer has the default size,
// allocated with a. Free the buffer with bufio_reader_free.
bufio_reader bufio_new_reader(mem_allocator* a, io_reader rd);

// bufio_new_reader_size returns a reader whose buffer has at least the
// specified size (and no less than bufio_min_read_buf_size), allocated
// with a. Free the buffer with bufio_reader_free.
bufio_reader bufio_new_reader_size(mem_allocator* a, io_reader rd, so_int size);

// bufio_fixed_reader returns a reader that uses the capacity of buf as its
// buffer. The capacity must be at least bufio_min_read_buf_size. The reader
// never allocates and doesn't own buf: freeing it does nothing.
bufio_reader bufio_fixed_reader(so_bytes buf, io_reader rd);

// bufio_reader_free frees the reader's buffer, if it allocated one. The
// reader must not be used after that.
void bufio_reader_free(bufio_reader* b);

// bufio_reader_size returns the size of the underlying buffer in bytes.
so_int bufio_reader_size(const bufio_reader* b);

// bufio_reader_reset discards any buffered data, resets all state, and
// switches the buffered reader to read from rd. It keeps the buffer.
void bufio_reader_reset(bufio_reader* b, io_reader rd);

// bufio_reader_buffered returns the number of bytes that can be read from
// the current buffer.
so_int bufio_reader_buffered(const bufio_reader* b);

// bufio_reader_peek stores a view of the next n bytes in out (if not NULL)
// without advancing the reader. If necessary, it reads more bytes into the
// buffer to make n bytes available. If the view is shorter than n bytes, it
// also returns an error explaining why: bufio_err_buffer_full if n is larger
// than the buffer size. It returns bufio_err_negative_count if n is
// negative.
//
// Calling peek prevents a bufio_reader_unread_byte or
// bufio_reader_unread_rune call from succeeding until the next read.
so_error* bufio_reader_peek(bufio_reader* b, so_int n, so_bytes* out);

// bufio_reader_discard skips the next n bytes and stores the number of
// bytes discarded in discarded (if not NULL). If it skips fewer than n
// bytes, it also returns an error. If 0 <= n <= bufio_reader_buffered(b),
// it is guaranteed to succeed without reading from the underlying reader.
so_error* bufio_reader_discard(bufio_reader* b, so_int n, so_int* discarded);

// bufio_reader_read reads data into p and stores the number of bytes read
// in n (if not NULL). The bytes come from at most one read on the
// underlying reader, so n may be less than p.len. At the end of the input,
// it returns io_eof with n == 0. It panics if the underlying reader returns
// an invalid count.
so_error* bufio_reader_read(bufio_reader* b, so_bytes p, so_int* n);

// bufio_reader_read_byte reads a single byte into c (if not NULL). If no
// byte is available, it returns an error.
so_error* bufio_reader_read_byte(bufio_reader* b, so_byte* c);

// bufio_reader_unread_byte unreads the last byte. Only the most recently
// read byte can be unread. It returns bufio_err_invalid_unread_byte if the
// most recent call on the reader was not a read operation. Notably,
// bufio_reader_peek and bufio_reader_discard are not read operations.
so_error* bufio_reader_unread_byte(bufio_reader* b);

// bufio_reader_read_rune reads a single UTF-8 encoded code point into r and
// stores its size in bytes in size (both if not NULL). If the encoding is
// invalid, it consumes one byte and reads utf8_rune_error with size 1.
so_error* bufio_reader_read_rune(bufio_reader* b, so_rune* r, so_int* size);

// bufio_reader_unread_rune unreads the last rune. It returns
// bufio_err_invalid_unread_rune if the most recent call on the reader was
// not a bufio_reader_read_rune. (In this regard it is stricter than
// bufio_reader_unread_byte, which unreads the last byte of any read.)
so_error* bufio_reader_unread_rune(bufio_reader* b);

// bufio_reader_read_slice reads until the first occurrence of delim in the
// input and stores a view of the bytes in the buffer in line (if not NULL).
// If it encounters an error before finding a delimiter, it stores all the
// data in the buffer and returns the error (often io_eof). It returns
// bufio_err_buffer_full if the buffer fills without a delimiter. It returns
// an error if and only if line does not end in delim.
//
// Because the view is overwritten by the next read, most callers should use
// bufio_reader_read_bytes or bufio_reader_read_string instead.
so_error* bufio_reader_read_slice(bufio_reader* b, so_byte delim, so_bytes* line);

// bufio_reader_read_bytes reads until the first occurrence of delim in the
// input and stores the data up to and including the delimiter in line. If
// it encounters an error before finding a delimiter, it stores the data
// read before the error and returns the error (often io_eof). It returns an
// error if and only if line does not end in delim.
//
// The line is allocated with a, with line.cap == line.len; the caller owns
// it and frees it with mem_delete_slice. An empty line is not allocated.
so_error* bufio_reader_read_bytes(bufio_reader* b, mem_allocator* a, so_byte delim, so_bytes* line);

// bufio_reader_read_string is like bufio_reader_read_bytes but stores the
// data in a string. The caller owns it and frees it with mem_delete_string.
so_error* bufio_reader_read_string(bufio_reader* b, mem_allocator* a, so_byte delim, so_string* s);

// bufio_reader_as_reader returns b as an io_reader that reads with
// bufio_reader_read. b must outlive the reader.
io_reader bufio_reader_as_reader(bufio_reader* b);
