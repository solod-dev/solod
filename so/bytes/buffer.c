// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/bytes/bytes.h"
#include "so/utf8/utf8.h"

// small_buffer_size is the initial capacity of an allocating buffer.
enum { small_buffer_size = 64 };

bytes_buffer bytes_new_buffer(mem_allocator* a) {
    so_assert(a != NULL, "bytes_new_buffer: null allocator");
    return (bytes_buffer){.a = a};
}

bytes_buffer bytes_fixed_buffer(so_bytes buf) {
    return (bytes_buffer){.buf = buf};
}

so_bytes bytes_buffer_bytes(const bytes_buffer* b) {
    return so_slice(b->buf, b->off, b->buf.len);
}

so_string bytes_buffer_string(const bytes_buffer* b) {
    return so_string_from_bytes(bytes_buffer_bytes(b));
}

so_int bytes_buffer_len(const bytes_buffer* b) {
    return b->buf.len - b->off;
}

so_int bytes_buffer_cap(const bytes_buffer* b) {
    return b->buf.cap;
}

so_int bytes_buffer_available(const bytes_buffer* b) {
    return b->buf.cap - b->buf.len;
}

void bytes_buffer_truncate(bytes_buffer* b, so_int n) {
    if (n == 0) {
        bytes_buffer_reset(b);
        return;
    }
    if (n < 0 || n > bytes_buffer_len(b)) so_panic("bytes_buffer_truncate: out of range");
    b->buf.len = b->off + n;
}

void bytes_buffer_reset(bytes_buffer* b) {
    b->buf.len = 0;
    b->off = 0;
}

void bytes_buffer_free(bytes_buffer* b) {
    if (b->a != NULL) {
        mem_free(b->a, b->buf.data, b->buf.cap, 1);
        b->buf = (so_bytes){0};
    }
    bytes_buffer_reset(b);
}

// slide moves the unread data to the start of the storage.
static void slide(bytes_buffer* b) {
    so_int m = bytes_buffer_len(b);
    if (b->off > 0) memmove(b->buf.data, b->buf.data + b->off, (size_t)m);
    b->buf.len = m;
    b->off = 0;
}

// grow makes room for at least n more bytes after the data. It reuses the
// space before the data when that is enough, and otherwise reallocates the
// storage to twice its capacity (or the size needed, if more). n must not
// be negative.
static void grow(bytes_buffer* b, so_int n) {
    so_int m = bytes_buffer_len(b);
    // If the buffer is empty, reset to recover space.
    if (m == 0 && b->off != 0) bytes_buffer_reset(b);
    so_int c = b->buf.cap;
    if (n <= c - b->buf.len) return;
    if (b->a == NULL) {
        if (n > c - m) so_panic("bytes_buffer: fixed buffer is full");
        slide(b);
        return;
    }
    if (n <= c / 2 - m) {
        // Sliding the data down is enough. Leave at least half the storage
        // free, so the copy cost is amortized over the writes.
        slide(b);
        return;
    }
    if (c > PTRDIFF_MAX - c - n) so_panic("bytes_buffer: too large");
    slide(b);
    so_int newcap = m + n > 2 * c ? m + n : 2 * c;
    if (newcap < small_buffer_size) newcap = small_buffer_size;
    b->buf.data = mem_realloc(b->a, b->buf.data, c, newcap, 1);
    b->buf.cap = newcap;
}

void bytes_buffer_grow(bytes_buffer* b, so_int n) {
    if (n < 0) so_panic("bytes_buffer_grow: negative count");
    grow(b, n);
}

void bytes_buffer_write(bytes_buffer* b, so_bytes p) {
    bytes_buffer_write_string(b, so_string_from_bytes(p));
}

void bytes_buffer_write_string(bytes_buffer* b, so_string s) {
    grow(b, s.len);
    if (s.len > 0) memcpy(b->buf.data + b->buf.len, s.data, (size_t)s.len);
    b->buf.len += s.len;
}

void bytes_buffer_write_byte(bytes_buffer* b, so_byte c) {
    grow(b, 1);
    b->buf.data[b->buf.len++] = c;
}

void bytes_buffer_write_rune(bytes_buffer* b, so_rune r) {
    if (0 <= r && r < utf8_rune_self) {
        bytes_buffer_write_byte(b, (so_byte)r);
        return;
    }
    so_byte enc[utf8_utf_max];
    so_int n = utf8_encode_rune(so_slice_from_array(so_bytes, enc), r);
    bytes_buffer_write_string(b, (so_string){enc, n});
}

so_error* bytes_buffer_read(bytes_buffer* b, so_bytes p, so_int* n) {
    if (n != NULL) *n = 0;
    so_int m = bytes_buffer_len(b);
    if (m == 0) {
        // Buffer is empty, reset to recover space.
        bytes_buffer_reset(b);
        return p.len == 0 ? NULL : &io_eof;
    }
    if (m > p.len) m = p.len;
    if (m > 0) memcpy(p.data, b->buf.data + b->off, (size_t)m);
    b->off += m;
    if (n != NULL) *n = m;
    return NULL;
}

so_bytes bytes_buffer_next(bytes_buffer* b, so_int n) {
    if (n < 0) so_panic("bytes_buffer_next: negative count");
    so_int m = bytes_buffer_len(b);
    if (n > m) n = m;
    so_bytes data = so_slice(b->buf, b->off, b->off + n);
    b->off += n;
    return data;
}

so_error* bytes_buffer_read_byte(bytes_buffer* b, so_byte* c) {
    if (bytes_buffer_len(b) == 0) {
        bytes_buffer_reset(b);
        if (c != NULL) *c = 0;
        return &io_eof;
    }
    so_byte v = b->buf.data[b->off++];
    if (c != NULL) *c = v;
    return NULL;
}

so_error* bytes_buffer_read_rune(bytes_buffer* b, so_rune* r, so_int* size) {
    so_rune v = 0;
    so_int n = 0;
    if (bytes_buffer_len(b) == 0) {
        bytes_buffer_reset(b);
        if (r != NULL) *r = v;
        if (size != NULL) *size = n;
        return &io_eof;
    }
    v = utf8_decode_rune(bytes_buffer_bytes(b), &n);
    b->off += n;
    if (r != NULL) *r = v;
    if (size != NULL) *size = n;
    return NULL;
}

so_error* bytes_buffer_read_from(bytes_buffer* b, io_reader r, int64_t* n) {
    // A fixed buffer reads into whatever space it has left.
    so_int min_read = b->a != NULL ? bytes_min_read : 1;
    int64_t total = 0;
    so_error* err = NULL;
    for (;;) {
        grow(b, min_read);
        so_bytes p = so_slice(b->buf, b->buf.len, b->buf.cap);
        so_int m = 0;
        so_error* e = io_reader_read(r, p, &m);
        if (m < 0 || m > p.len) so_panic("bytes_buffer_read_from: invalid read count");
        b->buf.len += m;
        total += m;
        if (e != NULL) {
            if (e != &io_eof) err = e;
            break;
        }
    }
    if (n != NULL) *n = total;
    return err;
}

so_error* bytes_buffer_write_to(bytes_buffer* b, io_writer w, int64_t* n) {
    so_int want = bytes_buffer_len(b);
    so_int m = 0;
    so_error* err = NULL;
    if (want > 0) {
        err = io_writer_write(w, bytes_buffer_bytes(b), &m);
        if (m < 0 || m > want) so_panic("bytes_buffer_write_to: invalid write count");
        b->off += m;
        if (err == NULL && m != want) err = &io_err_short_write;
    }
    if (err == NULL) {
        // The buffer is drained, reset to recover space.
        bytes_buffer_reset(b);
    }
    if (n != NULL) *n = m;
    return err;
}

static so_error* buffer_read(void* self, so_bytes p, so_int* n) {
    return bytes_buffer_read(self, p, n);
}

io_reader bytes_buffer_as_reader(bytes_buffer* b) {
    return (io_reader){.read = buffer_read, .self = b};
}

static so_error* buffer_write(void* self, so_bytes p, so_int* n) {
    bytes_buffer_write(self, p);
    *n = p.len;
    return NULL;
}

io_writer bytes_buffer_as_writer(bytes_buffer* b) {
    return (io_writer){.write = buffer_write, .self = b};
}
