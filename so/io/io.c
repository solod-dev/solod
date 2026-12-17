// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/io/io.h"

so_error io_eof = errors_new("EOF");
so_error io_err_no_progress = errors_new("io: multiple Read calls return no data or error");
so_error io_err_offset = errors_new("io: invalid offset");
so_error io_err_short_write = errors_new("io: short write");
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
