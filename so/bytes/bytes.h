// Package bytes implements functions for the manipulation of byte slices.
// Ported from Go's bytes, with only the commonly used functions so far.
//
// Trim and cut functions return subslices of the input: the result keeps
// the capacity, so appending to it may overwrite the rest of the input.
// They never allocate. An empty result has len == 0, and unspecified data and cap.
//
// Functions that take an allocator (clone, replace) always return a newly
// allocated slice with len == cap. The caller owns it and frees it with
// mem_delete_slice.
#pragma once

#include "so/builtin/builtin.h"
#include "so/io/io.h"
#include "so/mem/mem.h"
#include "so/strings/strings.h"

// --- Comparison ---

// bytes_equal reports whether a and b are the same length and contain the
// same bytes.
bool bytes_equal(so_bytes a, so_bytes b);

// bytes_compare returns an integer comparing two byte slices
// lexicographically. The result will be 0 if a == b, -1 if a < b, and +1 if
// a > b.
so_int bytes_compare(so_bytes a, so_bytes b);

// bytes_equal_fold reports whether s and t, interpreted as UTF-8 strings,
// are equal under simple Unicode case-folding, which is a more general form
// of case-insensitivity.
bool bytes_equal_fold(so_bytes s, so_bytes t);

// bytes_has_prefix reports whether the byte slice s begins with prefix.
bool bytes_has_prefix(so_bytes s, so_bytes prefix);

// bytes_has_suffix reports whether the byte slice s ends with suffix.
bool bytes_has_suffix(so_bytes s, so_bytes suffix);

// --- Searching ---

// bytes_contains reports whether subslice is within b.
bool bytes_contains(so_bytes b, so_bytes subslice);

// bytes_contains_any reports whether any of the UTF-8-encoded code points in
// chars are within b.
bool bytes_contains_any(so_bytes b, so_string chars);

// bytes_count counts the number of non-overlapping instances of sep in s.
// If sep is empty, bytes_count returns 1 + the number of UTF-8-encoded code
// points in s.
so_int bytes_count(so_bytes s, so_bytes sep);

// bytes_index returns the index of the first instance of sep in s, or -1 if
// sep is not present in s.
so_int bytes_index(so_bytes s, so_bytes sep);

// bytes_last_index returns the index of the last instance of sep in s, or -1
// if sep is not present in s.
so_int bytes_last_index(so_bytes s, so_bytes sep);

// bytes_index_byte returns the index of the first instance of c in b, or -1
// if c is not present in b.
so_int bytes_index_byte(so_bytes b, so_byte c);

// bytes_last_index_byte returns the index of the last instance of c in s, or
// -1 if c is not present in s.
so_int bytes_last_index_byte(so_bytes s, so_byte c);

// bytes_index_any interprets s as a sequence of UTF-8-encoded code points.
// It returns the byte index of the first occurrence in s of any of the code
// points in chars. It returns -1 if chars is empty or if there is no code
// point in common.
so_int bytes_index_any(so_bytes s, so_string chars);

// --- Trimming ---

// bytes_trim returns a subslice of s by slicing off all leading and trailing
// UTF-8-encoded code points contained in cutset.
so_bytes bytes_trim(so_bytes s, so_string cutset);

// bytes_trim_left returns a subslice of s by slicing off all leading
// UTF-8-encoded code points contained in cutset.
so_bytes bytes_trim_left(so_bytes s, so_string cutset);

// bytes_trim_right returns a subslice of s by slicing off all trailing
// UTF-8-encoded code points that are contained in cutset.
so_bytes bytes_trim_right(so_bytes s, so_string cutset);

// bytes_trim_space returns a subslice of s by slicing off all leading and
// trailing white space, as defined by Unicode.
so_bytes bytes_trim_space(so_bytes s);

// bytes_trim_prefix returns s without the provided leading prefix string.
// If s doesn't start with prefix, s is returned unchanged.
so_bytes bytes_trim_prefix(so_bytes s, so_bytes prefix);

// bytes_trim_suffix returns s without the provided trailing suffix string.
// If s doesn't end with suffix, s is returned unchanged.
so_bytes bytes_trim_suffix(so_bytes s, so_bytes suffix);

// --- Cutting ---

// bytes_cut slices s around the first instance of sep, setting before and
// after (if not NULL) to the text before and after sep, and reports whether
// sep appears in s. If sep does not appear in s, before is s and after is
// empty.
bool bytes_cut(so_bytes s, so_bytes sep, so_bytes* before, so_bytes* after);

// bytes_cut_prefix sets after (if not NULL) to s without the provided
// leading prefix and reports whether it found the prefix. If s doesn't start
// with prefix, after is s.
bool bytes_cut_prefix(so_bytes s, so_bytes prefix, so_bytes* after);

// bytes_cut_suffix sets before (if not NULL) to s without the provided
// ending suffix and reports whether it found the suffix. If s doesn't end
// with suffix, before is s.
bool bytes_cut_suffix(so_bytes s, so_bytes suffix, so_bytes* before);

// --- Building ---

// bytes_clone returns a copy of b. The returned slice is allocated; the
// caller owns it.
so_bytes bytes_clone(mem_allocator* a, so_bytes b);

// bytes_replace returns a copy of the slice s with the first n
// non-overlapping instances of old replaced by new. If old is empty, it
// matches at the beginning of the slice and after each UTF-8 sequence,
// yielding up to k+1 replacements for a k-rune slice. If n < 0, there is no
// limit on the number of replacements. The returned slice is allocated; the
// caller owns it.
so_bytes bytes_replace(mem_allocator* a, so_bytes s, so_bytes old, so_bytes new, so_int n);

// bytes_replace_all returns a copy of the slice s with all non-overlapping
// instances of old replaced by new. The returned slice is allocated; the
// caller owns it.
so_bytes bytes_replace_all(mem_allocator* a, so_bytes s, so_bytes old, so_bytes new);

// --- Reader ---

// bytes_reader reads from a byte slice. It's a thin wrapper for strings_reader.
// Unlike a bytes_buffer, a reader is read-only and supports seeking. It views
// the slice without copying, so the slice must stay alive and unchanged while
// the reader uses it. Its fields are private.
//
// The zero value operates like a reader of an empty slice.
typedef struct bytes_reader {
    strings_reader r;
} bytes_reader;

// bytes_new_reader returns a new reader reading from b.
bytes_reader bytes_new_reader(so_bytes b);

// bytes_reader_reset resets the reader to be reading from b.
void bytes_reader_reset(bytes_reader* r, so_bytes b);

// bytes_reader_len returns the number of bytes of the unread portion of the
// slice.
so_int bytes_reader_len(const bytes_reader* r);

// bytes_reader_size returns the original length of the underlying slice.
// It is the number of bytes available for reading via bytes_reader_read_at.
// The result is unaffected by any calls except bytes_reader_reset.
int64_t bytes_reader_size(const bytes_reader* r);

// bytes_reader_read reads up to b.len bytes into b and stores the number
// of bytes read in n (if not NULL). At the end of the slice it returns
// io_eof.
so_error* bytes_reader_read(bytes_reader* r, so_bytes b, so_int* n);

// bytes_reader_read_at reads up to b.len bytes into b, starting at offset
// off in the slice, and stores the number of bytes read in n (if not NULL).
// It returns io_eof if fewer than b.len bytes were read, and io_err_offset
// if off is negative. It does not change the reader's state.
so_error* bytes_reader_read_at(const bytes_reader* r, so_bytes b, int64_t off, so_int* n);

// bytes_reader_read_byte reads the next byte into c (if not NULL). At the
// end of the slice it returns io_eof.
so_error* bytes_reader_read_byte(bytes_reader* r, so_byte* c);

// bytes_reader_unread_byte steps back one byte. It returns io_err_unread
// at the beginning of the slice.
so_error* bytes_reader_unread_byte(bytes_reader* r);

// bytes_reader_read_rune reads the next UTF-8 encoded code point into ch
// and stores its size in bytes in size (both if not NULL). An invalid
// encoding reads as utf8_rune_error with size 1. At the end of the slice it
// returns io_eof.
so_error* bytes_reader_read_rune(bytes_reader* r, so_rune* ch, so_int* size);

// bytes_reader_unread_rune steps back one rune. It returns io_err_unread
// unless the previous operation was a successful bytes_reader_read_rune.
so_error* bytes_reader_unread_rune(bytes_reader* r);

// bytes_reader_seek sets the offset for the next read to offset,
// interpreted according to whence (io_seek_start, io_seek_current, or
// io_seek_end), and stores the new offset in abs (if not NULL). It returns
// io_err_whence for an unknown whence and io_err_offset if the new offset
// would be negative. Seeking past the end is allowed: reads then return
// io_eof.
so_error* bytes_reader_seek(bytes_reader* r, int64_t offset, so_int whence, int64_t* abs);

// bytes_reader_write_to writes the unread portion of the slice to w until
// there's no more data or an error occurs, and stores the number of bytes
// written in n (if not NULL). It returns io_err_short_write if w wrote fewer
// bytes without an error.
so_error* bytes_reader_write_to(bytes_reader* r, io_writer w, int64_t* n);

// bytes_reader_as_reader returns r as an io_reader. r must outlive the
// reader.
io_reader bytes_reader_as_reader(bytes_reader* r);

// --- Buffer ---

// bytes_min_read is the minimum slice size passed to a read call by
// bytes_buffer_read_from. As long as the buffer has at least
// bytes_min_read bytes beyond what is required to hold the contents of r,
// bytes_buffer_read_from will not grow the underlying buffer.
enum { bytes_min_read = 512 };

// bytes_buffer is a variable-sized buffer of bytes with read and write
// functions. Its fields are private. Do not copy a buffer that has data.
//
// The zero value is a fixed buffer with no space: reads report io_eof and
// the first write panics. Use bytes_new_buffer or bytes_fixed_buffer
// instead.
typedef struct bytes_buffer {
    mem_allocator* a;  // NULL for a fixed buffer
    so_bytes buf;      // contents are the bytes buf[off:len]
    so_int off;        // read at buf.data + off, write at buf.data + len
} bytes_buffer;

// bytes_new_buffer returns an empty buffer that allocates its storage with
// a. Free the storage with bytes_buffer_free.
bytes_buffer bytes_new_buffer(mem_allocator* a);

// bytes_fixed_buffer returns a buffer that uses buf as its storage, with
// buf[:len] as its initial contents. Use it to read existing data, or pass
// buf with len 0 to write into its capacity. The buffer never allocates, so
// a write that doesn't fit panics. It doesn't own buf: freeing the buffer
// only resets it.
bytes_buffer bytes_fixed_buffer(so_bytes buf);

// bytes_buffer_bytes returns a view of the unread portion of the buffer;
// bytes_buffer_bytes(b).len == bytes_buffer_len(b). It is valid until the
// next buffer modification (read, write, reset, truncate or free).
so_bytes bytes_buffer_bytes(const bytes_buffer* b);

// bytes_buffer_string returns a view of the unread portion of the buffer as
// a string. It doesn't copy, so it is valid only until the next buffer modification.
so_string bytes_buffer_string(const bytes_buffer* b);

// bytes_buffer_len returns the number of bytes of the unread portion of the
// buffer.
so_int bytes_buffer_len(const bytes_buffer* b);

// bytes_buffer_cap returns the capacity of the buffer's storage, that is,
// the total space allocated for the buffer's data.
so_int bytes_buffer_cap(const bytes_buffer* b);

// bytes_buffer_available returns how many bytes are unused in the buffer.
so_int bytes_buffer_available(const bytes_buffer* b);

// bytes_buffer_truncate discards all but the first n unread bytes from the
// buffer but continues to use the same storage. It panics if n is negative
// or greater than the length of the buffer.
void bytes_buffer_truncate(bytes_buffer* b, so_int n);

// bytes_buffer_reset resets the buffer to be empty, but it retains the
// storage for use by future writes. It is the same as
// bytes_buffer_truncate(b, 0).
void bytes_buffer_reset(bytes_buffer* b);

// bytes_buffer_free frees the storage and resets the buffer. After free,
// the buffer can be reused with new writes. A fixed buffer is only reset.
void bytes_buffer_free(bytes_buffer* b);

// bytes_buffer_grow grows the buffer's capacity, if necessary, to guarantee
// space for another n bytes. After bytes_buffer_grow(b, n), at least n
// bytes can be written to the buffer without another allocation. It panics
// if n is negative, if the buffer becomes too large, or if a fixed buffer
// doesn't have the space.
void bytes_buffer_grow(bytes_buffer* b, so_int n);

// bytes_buffer_write appends the contents of p to the buffer, growing the
// buffer as needed.
void bytes_buffer_write(bytes_buffer* b, so_bytes p);

// bytes_buffer_write_string appends the contents of s to the buffer,
// growing the buffer as needed.
void bytes_buffer_write_string(bytes_buffer* b, so_string s);

// bytes_buffer_write_byte appends the byte c to the buffer, growing the
// buffer as needed.
void bytes_buffer_write_byte(bytes_buffer* b, so_byte c);

// bytes_buffer_write_rune appends the UTF-8 encoding of Unicode code point
// r to the buffer, growing the buffer as needed. Invalid code points are
// written as utf8_rune_error.
void bytes_buffer_write_rune(bytes_buffer* b, so_rune r);

// bytes_buffer_read reads the next p.len bytes from the buffer or until the
// buffer is drained, and stores the number of bytes read in n (if not
// NULL). If the buffer has no data to return, it returns io_eof (unless
// p.len is zero); otherwise it returns NULL.
so_error* bytes_buffer_read(bytes_buffer* b, so_bytes p, so_int* n);

// bytes_buffer_next returns a view of the next n bytes from the buffer,
// advancing the buffer as if the bytes had been returned by
// bytes_buffer_read. If there are fewer than n bytes in the buffer, it
// returns the entire buffer. The view is valid until the next buffer
// modification. It panics if n is negative.
so_bytes bytes_buffer_next(bytes_buffer* b, so_int n);

// bytes_buffer_read_byte reads the next byte from the buffer into c (if not
// NULL). If no byte is available, it returns io_eof.
so_error* bytes_buffer_read_byte(bytes_buffer* b, so_byte* c);

// bytes_buffer_read_rune reads the next UTF-8-encoded Unicode code point
// from the buffer into r and its size in bytes into size (either may be
// NULL). If no bytes are available, it returns io_eof. If the bytes are an
// erroneous UTF-8 encoding, it consumes one byte and returns U+FFFD, 1.
so_error* bytes_buffer_read_rune(bytes_buffer* b, so_rune* r, so_int* size);

// bytes_buffer_read_from reads data from r until io_eof and appends it to
// the buffer, growing the buffer as needed. It stores the number of bytes
// read in n (if not NULL) and returns any error except io_eof encountered
// during the read. It panics if the buffer becomes too large, if a fixed
// buffer fills up before io_eof, or if r reports an invalid count.
so_error* bytes_buffer_read_from(bytes_buffer* b, io_reader r, int64_t* n);

// bytes_buffer_write_to writes data to w until the buffer is drained or an
// error occurs. It stores the number of bytes written in n (if not NULL)
// and returns any error encountered during the write. It returns
// io_err_short_write if w accepted fewer bytes without an error, and panics
// if w reports an invalid count.
so_error* bytes_buffer_write_to(bytes_buffer* b, io_writer w, int64_t* n);

// bytes_buffer_as_reader returns b as an io_reader that reads with
// bytes_buffer_read. b must outlive the reader.
io_reader bytes_buffer_as_reader(bytes_buffer* b);

// bytes_buffer_as_writer returns b as an io_writer that appends p to the
// buffer and never fails. b must outlive the writer.
io_writer bytes_buffer_as_writer(bytes_buffer* b);
