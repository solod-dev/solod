// Copyright 2017 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/strings/strings.h"
#include "so/utf8/utf8.h"

strings_builder strings_new_builder(mem_allocator* a) {
    so_assert(a != NULL, "strings_new_builder: null allocator");
    return (strings_builder){.a = a};
}

strings_builder strings_fixed_builder(so_bytes buf) {
    buf.len = 0;
    return (strings_builder){.buf = buf};
}

so_string strings_builder_string(const strings_builder* b) {
    return (so_string){b->buf.data, b->buf.len};
}

so_int strings_builder_len(const strings_builder* b) {
    return b->buf.len;
}

so_int strings_builder_cap(const strings_builder* b) {
    return b->buf.cap;
}

void strings_builder_reset(strings_builder* b) {
    b->buf.len = 0;
}

void strings_builder_free(strings_builder* b) {
    if (b->a == NULL) {
        // A fixed builder doesn't own its buffer.
        b->buf.len = 0;
        return;
    }
    mem_free(b->a, b->buf.data, b->buf.cap, 1);
    b->buf = (so_bytes){0};
}

// grow makes room for at least n more bytes, reallocating the buffer to
// twice its capacity plus n if needed. n must not be negative.
static void grow(strings_builder* b, so_int n) {
    so_bytes buf = b->buf;
    if (buf.cap - buf.len >= n) return;
    if (b->a == NULL) so_panic("strings_builder: fixed buffer is full");
    if (n > PTRDIFF_MAX - buf.len) so_panic("strings_builder: too large");
    // Fall back to the exact size if doubling would overflow.
    so_int cap = buf.cap <= (PTRDIFF_MAX - n) / 2 ? 2 * buf.cap + n : buf.len + n;
    b->buf.data = mem_realloc(b->a, buf.data, buf.cap, cap, 1);
    b->buf.cap = cap;
}

void strings_builder_grow(strings_builder* b, so_int n) {
    if (n < 0) so_panic("strings_builder_grow: negative count");
    grow(b, n);
}

void strings_builder_write(strings_builder* b, so_bytes p) {
    strings_builder_write_string(b, so_string_from_bytes(p));
}

void strings_builder_write_string(strings_builder* b, so_string s) {
    grow(b, s.len);
    if (s.len > 0) memcpy(b->buf.data + b->buf.len, s.data, (size_t)s.len);
    b->buf.len += s.len;
}

void strings_builder_write_byte(strings_builder* b, so_byte c) {
    grow(b, 1);
    b->buf.data[b->buf.len++] = c;
}

void strings_builder_write_rune(strings_builder* b, so_rune r) {
    if (0 <= r && r < utf8_rune_self) {
        strings_builder_write_byte(b, (so_byte)r);
        return;
    }
    so_byte enc[utf8_utf_max];
    so_int n = utf8_encode_rune(so_slice_from_array(so_bytes, enc), r);
    strings_builder_write_string(b, (so_string){enc, n});
}

so_string strings_builder_take(strings_builder* b) {
    if (b->a == NULL) so_panic("strings_builder_take: fixed builder");
    so_bytes buf = b->buf;
    // Shrink to the exact length, which is the size mem_delete_string frees.
    // With no buffer yet, this allocates an empty string.
    if (buf.data == NULL || buf.cap != buf.len) {
        buf.data = mem_realloc(b->a, buf.data, buf.cap, buf.len, 1);
    }
    b->buf = (so_bytes){0};
    return (so_string){buf.data, buf.len};
}

static so_error* builder_write(void* self, so_bytes p, so_int* n) {
    strings_builder_write(self, p);
    *n = p.len;
    return NULL;
}

io_writer strings_builder_as_writer(strings_builder* b) {
    return (io_writer){.write = builder_write, .self = b};
}
