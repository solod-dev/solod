// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/bufio/bufio.h"
#include "so/utf8/utf8.h"

static bufio_writer new_writer(mem_allocator* a, so_bytes buf, io_writer w) {
    return (bufio_writer){.a = a, .buf = buf, .wr = w};
}

bufio_writer bufio_new_writer(mem_allocator* a, io_writer w) {
    return bufio_new_writer_size(a, w, bufio_default_buf_size);
}

bufio_writer bufio_new_writer_size(mem_allocator* a, io_writer w, so_int size) {
    so_assert(a != NULL, "bufio_new_writer_size: null allocator");
    if (size <= 0) size = bufio_default_buf_size;
    return new_writer(a, mem_make_slice(a, so_bytes, size, size), w);
}

bufio_writer bufio_fixed_writer(so_bytes buf, io_writer w) {
    so_assert(buf.cap > 0, "bufio_fixed_writer: empty buffer");
    buf.len = buf.cap;
    return new_writer(NULL, buf, w);
}

void bufio_writer_free(bufio_writer* b) {
    if (b->a != NULL) mem_delete_slice(b->a, b->buf);
    b->buf = (so_bytes){0};
    b->n = 0;
}

so_int bufio_writer_size(const bufio_writer* b) {
    return b->buf.len;
}

void bufio_writer_reset(bufio_writer* b, io_writer w) {
    *b = new_writer(b->a, b->buf, w);
}

// wr_write writes p to the underlying writer, checking the count.
static so_error* wr_write(bufio_writer* b, so_bytes p, so_int* n) {
    *n = 0;
    so_error* err = io_writer_write(b->wr, p, n);
    if (*n < 0 || *n > p.len) so_panic("bufio: writer returned invalid count from write");
    return err;
}

so_error* bufio_writer_flush(bufio_writer* b) {
    if (b->err != NULL) return b->err;
    if (b->n == 0) return NULL;
    so_int n;
    so_error* err = wr_write(b, so_slice(b->buf, 0, b->n), &n);
    if (n < b->n && err == NULL) err = &io_err_short_write;
    if (err != NULL) {
        if (n > 0 && n < b->n) so_copy(so_slice(b->buf, 0, b->n - n), so_slice(b->buf, n, b->n));
        b->n -= n;
        b->err = err;
        return err;
    }
    b->n = 0;
    return NULL;
}

so_int bufio_writer_available(const bufio_writer* b) {
    return b->buf.len - b->n;
}

so_bytes bufio_writer_available_buffer(const bufio_writer* b) {
    return so_slice(b->buf, b->n, b->n);
}

so_int bufio_writer_buffered(const bufio_writer* b) {
    return b->n;
}

so_error* bufio_writer_write(bufio_writer* b, so_bytes p, so_int* n) {
    so_int nn = 0;
    while (p.len > bufio_writer_available(b) && b->err == NULL) {
        so_int m;
        if (bufio_writer_buffered(b) == 0) {
            // Large write, empty buffer.
            // Write directly from p to avoid copy.
            b->err = wr_write(b, p, &m);
        } else {
            m = so_copy(so_slice(b->buf, b->n, b->buf.len), p);
            b->n += m;
            bufio_writer_flush(b);
        }
        nn += m;
        p = so_slice(p, m, p.len);
    }
    if (b->err != NULL) {
        if (n != NULL) *n = nn;
        return b->err;
    }
    so_int m = so_copy(so_slice(b->buf, b->n, b->buf.len), p);
    b->n += m;
    if (n != NULL) *n = nn + m;
    return NULL;
}

so_error* bufio_writer_write_byte(bufio_writer* b, so_byte c) {
    if (b->err != NULL) return b->err;
    if (bufio_writer_available(b) <= 0 && bufio_writer_flush(b) != NULL) return b->err;
    b->buf.data[b->n] = c;
    b->n++;
    return NULL;
}

so_error* bufio_writer_write_rune(bufio_writer* b, so_rune r, so_int* size) {
    if (size != NULL) *size = 0;
    // Compare as uint32 to correctly handle negative runes.
    if ((uint32_t)r < utf8_rune_self) {
        so_error* err = bufio_writer_write_byte(b, (so_byte)r);
        if (err != NULL) return err;
        if (size != NULL) *size = 1;
        return NULL;
    }
    if (b->err != NULL) return b->err;
    so_int n = bufio_writer_available(b);
    if (n < utf8_utf_max) {
        bufio_writer_flush(b);
        if (b->err != NULL) return b->err;
        n = bufio_writer_available(b);
        if (n < utf8_utf_max) {
            // Can only happen if buffer is silly small.
            so_byte enc[utf8_utf_max];
            so_int len = utf8_encode_rune(so_make_slice(so_bytes, enc), r);
            return bufio_writer_write(b, (so_bytes){enc, len, so_countof(enc)}, size);
        }
    }
    so_int m = utf8_encode_rune(so_slice(b->buf, b->n, b->buf.len), r);
    b->n += m;
    if (size != NULL) *size = m;
    return NULL;
}

so_error* bufio_writer_write_string(bufio_writer* b, so_string s, so_int* n) {
    // Writers must not modify p, so viewing s as bytes is safe.
    return bufio_writer_write(b, so_string_bytes(s), n);
}

static so_error* writer_write(void* self, so_bytes p, so_int* n) {
    return bufio_writer_write(self, p, n);
}

io_writer bufio_writer_as_writer(bufio_writer* b) {
    return (io_writer){.self = b, .write = writer_write};
}
