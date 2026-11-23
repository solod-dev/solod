// Copyright 2012 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/bytes/bytes.h"

// The reader is a thin wrapper for strings_reader. Every function
// forwards to it with the slice viewed as a string.

bytes_reader bytes_new_reader(so_bytes b) {
    return (bytes_reader){strings_new_reader(so_string_from_bytes(b))};
}

void bytes_reader_reset(bytes_reader* r, so_bytes b) {
    strings_reader_reset(&r->r, so_string_from_bytes(b));
}

so_int bytes_reader_len(const bytes_reader* r) {
    return strings_reader_len(&r->r);
}

int64_t bytes_reader_size(const bytes_reader* r) {
    return strings_reader_size(&r->r);
}

so_error* bytes_reader_read(bytes_reader* r, so_bytes b, so_int* n) {
    return strings_reader_read(&r->r, b, n);
}

so_error* bytes_reader_read_at(const bytes_reader* r, so_bytes b, int64_t off, so_int* n) {
    return strings_reader_read_at(&r->r, b, off, n);
}

so_error* bytes_reader_read_byte(bytes_reader* r, so_byte* c) {
    return strings_reader_read_byte(&r->r, c);
}

so_error* bytes_reader_unread_byte(bytes_reader* r) {
    return strings_reader_unread_byte(&r->r);
}

so_error* bytes_reader_read_rune(bytes_reader* r, so_rune* ch, so_int* size) {
    return strings_reader_read_rune(&r->r, ch, size);
}

so_error* bytes_reader_unread_rune(bytes_reader* r) {
    return strings_reader_unread_rune(&r->r);
}

so_error* bytes_reader_seek(bytes_reader* r, int64_t offset, int whence, int64_t* abs) {
    return strings_reader_seek(&r->r, offset, whence, abs);
}

so_error* bytes_reader_write_to(bytes_reader* r, io_writer w, int64_t* n) {
    return strings_reader_write_to(&r->r, w, n);
}

static so_error* reader_read(void* self, so_bytes p, so_int* n) {
    return bytes_reader_read(self, p, n);
}

io_reader bytes_reader_as_reader(bytes_reader* r) {
    return (io_reader){.read = reader_read, .self = r};
}
