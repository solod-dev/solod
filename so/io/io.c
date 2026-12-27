// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/io/io.h"

so_error io_eof = errors_new("EOF");
so_error io_err_invalid_write = errors_new("io: Write returned impossible count");
so_error io_err_no_progress = errors_new("io: multiple Read calls return no data or error");
so_error io_err_offset = errors_new("io: invalid offset");
so_error io_err_short_buffer = errors_new("io: short buffer");
so_error io_err_short_write = errors_new("io: short write");
so_error io_err_unexpected_eof = errors_new("io: unexpected EOF");
so_error io_err_unread = errors_new("io: cannot unread previous read operation");
so_error io_err_whence = errors_new("io: invalid whence");

so_error* io_reader_read(io_reader r, so_bytes p, so_int* n) {
    so_int m;
    return r.read(r.self, p, n != NULL ? n : &m);
}

so_error* io_writer_write(io_writer w, so_bytes p, so_int* n) {
    so_int m;
    return w.write(w.self, p, n != NULL ? n : &m);
}

so_error* io_write_string(io_writer w, so_string s, so_int* n) {
    // Writers must not modify p, so viewing s as bytes is safe.
    so_bytes p = {(so_byte*)s.data, s.len, s.len};
    return io_writer_write(w, p, n);
}

static so_error* discard_write(void* self, so_bytes p, so_int* n) {
    (void)self;
    *n = p.len;
    return NULL;
}

const io_writer io_discard = {.self = NULL, .write = discard_write};

io_limited_reader io_limit_reader(io_reader r, int64_t n) {
    return (io_limited_reader){.r = r, .n = n};
}

so_error* io_limited_reader_read(io_limited_reader* l, so_bytes p, so_int* n) {
    if (l->n <= 0) {
        if (n != NULL) *n = 0;
        return &io_eof;
    }
    if ((int64_t)p.len > l->n) {
        p = (so_bytes){p.data, (so_int)l->n, (so_int)l->n};
    }
    so_int nr = 0;
    so_error* err = io_reader_read(l->r, p, &nr);
    if (nr < 0 || nr > p.len) so_panic("io: reader returned invalid count from read");
    l->n -= nr;
    if (n != NULL) *n = nr;
    return err;
}

static so_error* limited_read(void* self, so_bytes p, so_int* n) {
    return io_limited_reader_read(self, p, n);
}

io_reader io_limited_reader_as_reader(io_limited_reader* l) {
    return (io_reader){.self = l, .read = limited_read};
}

so_error* io_copy(io_writer dst, io_reader src, int64_t* n) {
    so_byte buf[io_default_buf_size];
    return io_copy_buffer(dst, src, so_make_slice(so_bytes, buf), n);
}

so_error* io_copy_buffer(io_writer dst, io_reader src, so_bytes buf, int64_t* n) {
    so_assert(buf.len > 0, "io_copy_buffer: empty buffer");
    int64_t written = 0;
    so_error* err = NULL;
    for (;;) {
        so_int nr = 0;
        so_error* er = io_reader_read(src, buf, &nr);
        if (nr < 0 || nr > buf.len) so_panic("io: reader returned invalid count from read");
        if (nr > 0) {
            so_int nw = 0;
            so_error* ew = io_writer_write(dst, (so_bytes){buf.data, nr, nr}, &nw);
            if (nw < 0 || nw > nr) {
                nw = 0;
                if (ew == NULL) ew = &io_err_invalid_write;
            }
            written += nw;
            if (ew != NULL) {
                err = ew;
                break;
            }
            if (nw != nr) {
                err = &io_err_short_write;
                break;
            }
        }
        if (er != NULL) {
            if (er != &io_eof) err = er;
            break;
        }
    }
    if (n != NULL) *n = written;
    return err;
}

so_error* io_read_full(io_reader r, so_bytes buf, so_int* n) {
    so_int total = 0;
    so_error* err = NULL;
    while (total < buf.len && err == NULL) {
        so_int nn = 0;
        so_bytes rest = {buf.data + total, buf.len - total, buf.len - total};
        err = io_reader_read(r, rest, &nn);
        if (nn < 0 || nn > rest.len) so_panic("io: reader returned invalid count from read");
        total += nn;
    }
    if (total == buf.len) {
        err = NULL;
    } else if (total > 0 && err == &io_eof) {
        err = &io_err_unexpected_eof;
    }
    if (n != NULL) *n = total;
    return err;
}
