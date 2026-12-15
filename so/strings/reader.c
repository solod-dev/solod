// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/strings/strings.h"
#include "so/utf8/utf8.h"

// set_n stores n in out (if not NULL) and returns err.
static so_error* set_n(so_int* out, so_int n, so_error* err) {
    if (out != NULL) *out = n;
    return err;
}

strings_reader strings_new_reader(so_string s) {
    return (strings_reader){.s = s, .prev_rune = -1};
}

void strings_reader_reset(strings_reader* r, so_string s) {
    *r = strings_new_reader(s);
}

so_int strings_reader_len(const strings_reader* r) {
    if (r->i >= r->s.len) return 0;
    return r->s.len - (so_int)r->i;
}

int64_t strings_reader_size(const strings_reader* r) {
    return r->s.len;
}

// copy_from copies as much of s[i:] into b as fits and returns the count.
static so_int copy_from(so_bytes b, so_string s, so_int i) {
    so_int n = s.len - i < b.len ? s.len - i : b.len;
    if (n > 0) memcpy(b.data, s.data + i, (size_t)n);
    return n;
}

so_error* strings_reader_read(strings_reader* r, so_bytes b, so_int* n) {
    if (r->i >= r->s.len) return set_n(n, 0, &io_eof);
    r->prev_rune = -1;
    so_int m = copy_from(b, r->s, (so_int)r->i);
    r->i += m;
    return set_n(n, m, NULL);
}

so_error* strings_reader_read_at(const strings_reader* r, so_bytes b, int64_t off, so_int* n) {
    if (off < 0) return set_n(n, 0, &io_err_offset);
    if (off >= r->s.len) return set_n(n, 0, &io_eof);
    so_int m = copy_from(b, r->s, (so_int)off);
    return set_n(n, m, m < b.len ? &io_eof : NULL);
}

so_error* strings_reader_read_byte(strings_reader* r, so_byte* c) {
    r->prev_rune = -1;
    so_byte b = 0;
    so_error* err = &io_eof;
    if (r->i < r->s.len) {
        b = r->s.data[r->i++];
        err = NULL;
    }
    if (c != NULL) *c = b;
    return err;
}

so_error* strings_reader_unread_byte(strings_reader* r) {
    if (r->i <= 0) return &io_err_unread;
    r->prev_rune = -1;
    r->i--;
    return NULL;
}

so_error* strings_reader_read_rune(strings_reader* r, so_rune* ch, so_int* size) {
    so_rune c = 0;
    so_int n = 0;
    if (r->i >= r->s.len) {
        r->prev_rune = -1;
        if (ch != NULL) *ch = c;
        return set_n(size, n, &io_eof);
    }
    r->prev_rune = (so_int)r->i;
    c = r->s.data[r->i];
    if (c < utf8_rune_self) {
        n = 1;
    } else {
        c = utf8_decode_rune_in_string(so_string_slice(r->s, (so_int)r->i, r->s.len), &n);
    }
    r->i += n;
    if (ch != NULL) *ch = c;
    return set_n(size, n, NULL);
}

so_error* strings_reader_unread_rune(strings_reader* r) {
    if (r->i <= 0) return &io_err_unread;
    if (r->prev_rune < 0) return &io_err_unread;
    r->i = r->prev_rune;
    r->prev_rune = -1;
    return NULL;
}

so_error* strings_reader_seek(strings_reader* r, int64_t offset, so_int whence, int64_t* abs) {
    r->prev_rune = -1;
    int64_t base;
    switch (whence) {
        case io_seek_start:
            base = 0;
            break;
        case io_seek_current:
            base = r->i;
            break;
        case io_seek_end:
            base = r->s.len;
            break;
        default:
            if (abs != NULL) *abs = 0;
            return &io_err_whence;
    }
    // base is never negative, so the sum can only overflow upwards. Go's
    // wrapped sum is negative there, so it fails the same check.
    int64_t pos;
    if (__builtin_add_overflow(base, offset, &pos) || pos < 0) {
        if (abs != NULL) *abs = 0;
        return &io_err_offset;
    }
    r->i = pos;
    if (abs != NULL) *abs = pos;
    return NULL;
}

so_error* strings_reader_write_to(strings_reader* r, io_writer w, int64_t* n) {
    r->prev_rune = -1;
    if (r->i >= r->s.len) {
        if (n != NULL) *n = 0;
        return NULL;
    }
    so_string s = so_string_slice(r->s, (so_int)r->i, r->s.len);
    so_int m;
    so_error* err = io_write_string(w, s, &m);
    if (m < 0 || m > s.len) so_panic("strings_reader_write_to: invalid write count");
    r->i += m;
    if (m != s.len && err == NULL) err = &io_err_short_write;
    if (n != NULL) *n = m;
    return err;
}

static so_error* reader_read(void* self, so_bytes p, so_int* n) {
    return strings_reader_read(self, p, n);
}

io_reader strings_reader_as_reader(strings_reader* r) {
    return (io_reader){.self = r, .read = reader_read};
}
