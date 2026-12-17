// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/bufio/bufio.h"
#include "so/bytes/bytes.h"
#include "so/utf8/utf8.h"

// max_consecutive_empty_reads is how many times fill tries a reader that
// returns no data and no error before giving up with io_err_no_progress.
enum { max_consecutive_empty_reads = 100 };

so_error bufio_err_invalid_unread_byte = errors_new("bufio: invalid use of UnreadByte");
so_error bufio_err_invalid_unread_rune = errors_new("bufio: invalid use of UnreadRune");
so_error bufio_err_buffer_full = errors_new("bufio: buffer full");
so_error bufio_err_negative_count = errors_new("bufio: negative count");

static bufio_reader new_reader(mem_allocator* a, so_bytes buf, io_reader rd) {
    return (bufio_reader){
        .a = a,
        .buf = buf,
        .rd = rd,
        .last_byte = -1,
        .last_rune_size = -1,
    };
}

bufio_reader bufio_new_reader(mem_allocator* a, io_reader rd) {
    return bufio_new_reader_size(a, rd, bufio_default_buf_size);
}

bufio_reader bufio_new_reader_size(mem_allocator* a, io_reader rd, so_int size) {
    so_assert(a != NULL, "bufio_new_reader_size: null allocator");
    if (size < bufio_min_read_buf_size) size = bufio_min_read_buf_size;
    return new_reader(a, mem_make_slice(a, so_bytes, size, size), rd);
}

bufio_reader bufio_fixed_reader(so_bytes buf, io_reader rd) {
    so_assert(buf.cap >= bufio_min_read_buf_size, "bufio_fixed_reader: buffer too small");
    buf.len = buf.cap;
    return new_reader(NULL, buf, rd);
}

void bufio_reader_free(bufio_reader* b) {
    if (b->a != NULL) mem_delete_slice(b->a, b->buf);
    b->buf = (so_bytes){0};
    b->r = b->w = 0;
}

so_int bufio_reader_size(const bufio_reader* b) {
    return b->buf.len;
}

void bufio_reader_reset(bufio_reader* b, io_reader rd) {
    *b = new_reader(b->a, b->buf, rd);
}

so_int bufio_reader_buffered(const bufio_reader* b) {
    return b->w - b->r;
}

// rd_read reads from the underlying reader into p, checking the count.
static so_error* rd_read(bufio_reader* b, so_bytes p, so_int* n) {
    *n = 0;
    so_error* err = io_reader_read(b->rd, p, n);
    if (*n < 0 || *n > p.len) so_panic("bufio: reader returned invalid count from read");
    return err;
}

// fill reads a new chunk into the buffer.
static void fill(bufio_reader* b) {
    // Slide existing data to beginning.
    if (b->r > 0) {
        memmove(b->buf.data, b->buf.data + b->r, (size_t)(b->w - b->r));
        b->w -= b->r;
        b->r = 0;
    }
    if (b->w >= b->buf.len) so_panic("bufio: tried to fill full buffer");

    // Read new data: try a limited number of times.
    for (so_int i = max_consecutive_empty_reads; i > 0; i--) {
        so_int n;
        so_error* err = rd_read(b, so_slice(b->buf, b->w, b->buf.len), &n);
        b->w += n;
        if (err != NULL) {
            b->err = err;
            return;
        }
        if (n > 0) return;
    }
    b->err = &io_err_no_progress;
}

// read_err returns the pending error and clears it.
static so_error* read_err(bufio_reader* b) {
    so_error* err = b->err;
    b->err = NULL;
    return err;
}

so_error* bufio_reader_peek(bufio_reader* b, so_int n, so_bytes* out) {
    if (out != NULL) *out = (so_bytes){0};
    if (n < 0) return &bufio_err_negative_count;

    b->last_byte = -1;
    b->last_rune_size = -1;

    while (b->w - b->r < n && b->w - b->r < b->buf.len && b->err == NULL) {
        fill(b);  // b->w - b->r < b->buf.len => buffer is not full
    }

    if (n > b->buf.len) {
        if (out != NULL) *out = so_slice(b->buf, b->r, b->w);
        return &bufio_err_buffer_full;
    }

    // 0 <= n <= b->buf.len
    so_error* err = NULL;
    so_int avail = b->w - b->r;
    if (avail < n) {
        // Not enough data in buffer.
        n = avail;
        err = read_err(b);
        if (err == NULL) err = &bufio_err_buffer_full;
    }
    if (out != NULL) *out = so_slice(b->buf, b->r, b->r + n);
    return err;
}

so_error* bufio_reader_discard(bufio_reader* b, so_int n, so_int* discarded) {
    if (discarded != NULL) *discarded = 0;
    if (n < 0) return &bufio_err_negative_count;
    if (n == 0) return NULL;

    b->last_byte = -1;
    b->last_rune_size = -1;

    so_int remain = n;
    for (;;) {
        so_int skip = bufio_reader_buffered(b);
        if (skip == 0) {
            fill(b);
            skip = bufio_reader_buffered(b);
        }
        if (skip > remain) skip = remain;
        b->r += skip;
        remain -= skip;
        if (discarded != NULL) *discarded = n - remain;
        if (remain == 0) return NULL;
        if (b->err != NULL) return read_err(b);
    }
}

so_error* bufio_reader_read(bufio_reader* b, so_bytes p, so_int* n) {
    so_int m;
    if (n == NULL) n = &m;
    *n = 0;
    if (p.len == 0) {
        if (bufio_reader_buffered(b) > 0) return NULL;
        return read_err(b);
    }
    if (b->r == b->w) {
        if (b->err != NULL) return read_err(b);
        if (p.len >= b->buf.len) {
            // Large read, empty buffer.
            // Read directly into p to avoid copy.
            b->err = rd_read(b, p, n);
            if (*n > 0) {
                b->last_byte = p.data[*n - 1];
                b->last_rune_size = -1;
            }
            return read_err(b);
        }
        // One read.
        // Do not use fill, which will loop.
        b->r = 0;
        b->w = 0;
        b->err = rd_read(b, b->buf, n);
        if (*n == 0) return read_err(b);
        b->w += *n;
    }

    // Copy as much as we can.
    *n = p.len < b->w - b->r ? p.len : b->w - b->r;
    memcpy(p.data, b->buf.data + b->r, (size_t)*n);
    b->r += *n;
    b->last_byte = b->buf.data[b->r - 1];
    b->last_rune_size = -1;
    return NULL;
}

so_error* bufio_reader_read_byte(bufio_reader* b, so_byte* c) {
    if (c != NULL) *c = 0;
    b->last_rune_size = -1;
    while (b->r == b->w) {
        if (b->err != NULL) return read_err(b);
        fill(b);  // buffer is empty
    }
    so_byte v = b->buf.data[b->r++];
    b->last_byte = v;
    if (c != NULL) *c = v;
    return NULL;
}

so_error* bufio_reader_unread_byte(bufio_reader* b) {
    if (b->last_byte < 0 || (b->r == 0 && b->w > 0)) return &bufio_err_invalid_unread_byte;
    // b->r > 0 || b->w == 0
    if (b->r > 0) {
        b->r--;
    } else {
        // b->r == 0 && b->w == 0
        b->w = 1;
    }
    b->buf.data[b->r] = (so_byte)b->last_byte;
    b->last_byte = -1;
    b->last_rune_size = -1;
    return NULL;
}

so_error* bufio_reader_read_rune(bufio_reader* b, so_rune* r, so_int* size) {
    if (r != NULL) *r = 0;
    if (size != NULL) *size = 0;
    while (b->r + utf8_utf_max > b->w && !utf8_full_rune(so_slice(b->buf, b->r, b->w)) && b->err == NULL &&
           b->w - b->r < b->buf.len) {
        fill(b);  // b->w - b->r < b->buf.len => buffer is not full
    }
    b->last_rune_size = -1;
    if (b->r == b->w) return read_err(b);
    so_int n;
    so_rune v = utf8_decode_rune(so_slice(b->buf, b->r, b->w), &n);
    b->r += n;
    b->last_byte = b->buf.data[b->r - 1];
    b->last_rune_size = n;
    if (r != NULL) *r = v;
    if (size != NULL) *size = n;
    return NULL;
}

so_error* bufio_reader_unread_rune(bufio_reader* b) {
    if (b->last_rune_size < 0 || b->r < b->last_rune_size) return &bufio_err_invalid_unread_rune;
    b->r -= b->last_rune_size;
    b->last_byte = -1;
    b->last_rune_size = -1;
    return NULL;
}

so_error* bufio_reader_read_slice(bufio_reader* b, so_byte delim, so_bytes* line) {
    so_bytes v = {0};
    so_error* err = NULL;
    so_int s = 0;  // search start index
    for (;;) {
        // Search buffer.
        so_int i = bytes_index_byte(so_slice(b->buf, b->r + s, b->w), delim);
        if (i >= 0) {
            i += s;
            v = so_slice(b->buf, b->r, b->r + i + 1);
            b->r += i + 1;
            break;
        }

        // Pending error?
        if (b->err != NULL) {
            v = so_slice(b->buf, b->r, b->w);
            b->r = b->w;
            err = read_err(b);
            break;
        }

        // Buffer full?
        if (bufio_reader_buffered(b) >= b->buf.len) {
            b->r = b->w;
            v = b->buf;
            err = &bufio_err_buffer_full;
            break;
        }

        s = b->w - b->r;  // do not rescan area we scanned before

        fill(b);  // buffer is not full
    }

    // Handle last byte, if any.
    if (v.len > 0) {
        b->last_byte = v.data[v.len - 1];
        b->last_rune_size = -1;
    }
    if (line != NULL) *line = v;
    return err;
}

so_error* bufio_reader_read_bytes(bufio_reader* b, mem_allocator* a, so_byte delim, so_bytes* line) {
    so_bytes frag;
    so_error* err = bufio_reader_read_slice(b, delim, &frag);
    if (line == NULL) {
        while (err == &bufio_err_buffer_full) err = bufio_reader_read_slice(b, delim, NULL);
        return err;
    }
    if (err != &bufio_err_buffer_full) {
        // Fast path: copy the only fragment, which points into the buffer.
        so_bytes v = {0};
        if (frag.len > 0) {
            v = mem_make_slice(a, so_bytes, frag.len, frag.len);
            memcpy(v.data, frag.data, (size_t)frag.len);
        }
        *line = v;
        return err;
    }

    // Slow path: collect the fragments, then shrink to fit.
    so_bytes v = {0};
    for (;;) {
        v = mem_grow_slice(a, v, frag.len);
        memcpy(v.data + v.len, frag.data, (size_t)frag.len);
        v.len += frag.len;
        if (err != &bufio_err_buffer_full) break;
        err = bufio_reader_read_slice(b, delim, &frag);
    }
    if (v.cap > v.len) {
        v.data = mem_realloc(a, v.data, v.cap, v.len, 1);
        v.cap = v.len;
    }
    *line = v;
    return err;
}

so_error* bufio_reader_read_string(bufio_reader* b, mem_allocator* a, so_byte delim, so_string* s) {
    so_bytes line;
    so_error* err = bufio_reader_read_bytes(b, a, delim, s != NULL ? &line : NULL);
    if (s != NULL) *s = so_bytes_string(line);
    return err;
}

static so_error* reader_read(void* self, so_bytes p, so_int* n) {
    return bufio_reader_read(self, p, n);
}

io_reader bufio_reader_as_reader(bufio_reader* b) {
    return (io_reader){.self = b, .read = reader_read};
}
