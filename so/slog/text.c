// Copyright 2022 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// The text handler, ported from Go's log/slog/text_handler.go.

#include "so/slog/slog.h"
#include "so/strconv/strconv.h"
#include "so/unicode/unicode.h"
#include "so/utf8/utf8.h"

// --- Output buffer ---

enum { out_size = 1024 };

// out collects a record and writes it in pieces of up to out_size bytes.
// After a failed write, it keeps the error and drops the rest.
typedef struct {
    io_writer w;
    so_error* err;
    so_int len;
    so_byte data[out_size];
} out;

// flush writes the buffered bytes.
static void flush(out* o) {
    if (o->len > 0 && o->err == NULL) {
        o->err = io_writer_write(o->w, (so_bytes){o->data, o->len, o->len}, NULL);
    }
    o->len = 0;
}

// reserve returns the free space of the buffer, an empty slice with
// capacity for at least n bytes. Append to it and pass the result to commit.
static so_bytes reserve(out* o, so_int n) {
    if (out_size - o->len < n) flush(o);
    return (so_bytes){o->data + o->len, 0, out_size - o->len};
}

// commit adds the bytes appended to a slice from reserve.
static void commit(out* o, so_bytes b) {
    o->len += b.len;
}

static void put_byte(out* o, so_byte c) {
    commit(o, so_append(reserve(o, 1), c));
}

static void put(out* o, so_string s) {
    while (s.len > 0) {
        so_bytes b = reserve(o, 1);
        so_int n = s.len < b.cap ? s.len : b.cap;
        commit(o, so_extend(b, so_string_slice(s, 0, n)));
        s = so_string_slice(s, n, s.len);
    }
}

// --- Strings ---

// needs_quoting reports whether s must be quoted.
static bool needs_quoting(so_string s) {
    if (s.len == 0) return true;
    for (so_int i = 0; i < s.len;) {
        so_byte b = s.data[i];
        if (b < utf8_rune_self) {
            // Quote anything except a backslash that would need quoting in
            // a JSON string, as well as space and '='.
            if (b == ' ' || b == '=' || b == '"' || b < ' ') return true;
            i++;
            continue;
        }
        so_int size;
        so_rune r = utf8_decode_rune_in_string(so_string_slice(s, i, s.len), &size);
        if (r == utf8_rune_error || unicode_is_space(r) || !strconv_is_print(r)) return true;
        i += size;
    }
    return false;
}

// put_quoted writes s quoted with strconv_quote, a chunk at a time. Each
// chunk is as long as its worst-case quoting fits in the free space.
static void put_quoted(out* o, so_string s) {
    put_byte(o, '"');
    while (s.len > 0) {
        // A chunk must hold at least one whole rune.
        so_int n = (out_size - o->len - 2) / 4;
        if (n < utf8_utf_max) {
            flush(o);
            n = (out_size - 2) / 4;
        }
        if (n < s.len) {
            // Don't split a rune: back up to its first byte.
            for (int i = 0; i < utf8_utf_max - 1 && (s.data[n] & 0xC0) == 0x80; i++) n--;
        } else {
            n = s.len;
        }
        // Quote the chunk into the buffer and drop its quotes.
        so_bytes q = strconv_append_quote(reserve(o, 4 * n + 2), so_string_slice(s, 0, n));
        memmove(q.data, q.data + 1, (size_t)(q.len - 2));
        q.len -= 2;
        commit(o, q);
        s = so_string_slice(s, n, s.len);
    }
    put_byte(o, '"');
}

// put_string writes s, quoted if it needs to be.
static void put_string(out* o, so_string s) {
    if (needs_quoting(s)) {
        put_quoted(o, s);
    } else {
        put(o, s);
    }
}

// --- Values ---

// put_time writes t in RFC 3339 format with milliseconds.
static void put_time(out* o, time_time t) {
    so_byte buf[time_max_format_len];
    so_string s = time_time_format(t, so_make_slice(so_bytes, buf), time_rfc3339);
    // The seconds end 9 bytes after the 'T', before the offset.
    so_int end = 0;
    while (s.data[end] != 'T') end++;
    end += 9;
    put(o, so_string_slice(s, 0, end));
    so_int ms = time_time_nanosecond(t) / 1000000;
    so_bytes b = so_append(reserve(o, 4), '.');
    b = so_append(b, (so_byte)('0' + ms / 100), (so_byte)('0' + ms / 10 % 10), (so_byte)('0' + ms % 10));
    commit(o, b);
    put(o, so_string_slice(s, end, s.len));
}

static void put_value(out* o, slog_value v) {
    switch (v.kind) {
        case slog_kind_bool:
            put(o, strconv_format_bool(v.b));
            break;
        case slog_kind_duration:
            o->len += time_duration_string(v.dur, reserve(o, time_max_duration_len)).len;
            break;
        case slog_kind_error:
            put_string(o, v.err == NULL ? so_str("<nil>") : so_make_string(v.err->msg));
            break;
        case slog_kind_float64:
            commit(o, strconv_append_float(reserve(o, strconv_max_float64_len), v.f64, 'g', -1, 64));
            break;
        case slog_kind_int64:
            commit(o, strconv_append_int(reserve(o, strconv_max_int_base10_len), v.i64, 10));
            break;
        case slog_kind_string:
            put_string(o, v.str);
            break;
        case slog_kind_time:
            put_time(o, v.time);
            break;
        case slog_kind_uint64:
            commit(o, strconv_append_uint(reserve(o, strconv_max_uint_base10_len), v.u64, 10));
            break;
    }
}

// --- Handler ---

slog_text_handler slog_new_text_handler(io_writer w, slog_level level) {
    return (slog_text_handler){w, level};
}

static bool text_enabled(void* self, slog_level level) {
    slog_text_handler* h = self;
    return level >= h->level;
}

static so_error* text_handle(void* self, const slog_record* r) {
    slog_text_handler* h = self;
    out o;
    o.w = h->w;
    o.err = NULL;
    o.len = 0;
    if (!time_time_is_zero(r->time)) {
        put(&o, so_str("time="));
        put_time(&o, r->time);
        put_byte(&o, ' ');
    }
    put(&o, so_str("level="));
    o.len += slog_level_string(r->level, reserve(&o, slog_max_level_len)).len;
    put(&o, so_str(" msg="));
    put_string(&o, r->message);
    for (so_int i = 0; i < r->attrs.len; i++) {
        put_byte(&o, ' ');
        put_string(&o, r->attrs.data[i].key);
        put_byte(&o, '=');
        put_value(&o, r->attrs.data[i].value);
    }
    put_byte(&o, '\n');
    flush(&o);
    return o.err;
}

slog_handler slog_text_handler_as_handler(slog_text_handler* h) {
    return (slog_handler){h, text_enabled, text_handle};
}
