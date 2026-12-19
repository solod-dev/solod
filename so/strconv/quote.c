// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Quoting, ported from Go's strconv/quote.go.

#include "so/strconv/strconv.h"
#include "so/utf8/utf8.h"

static const char lowerhex[] = "0123456789abcdef";

bool strconv_is_print(so_rune r) {
    // Latin-1 exactly as in Go.
    if (r <= 0xFF) {
        if (0x20 <= r && r <= 0x7E) {
            // All the ASCII is printable from space through DEL-1.
            return true;
        }
        if (0xA1 <= r && r <= 0xFF) {
            // Similarly for ¡ through ÿ...
            return r != 0xAD;  // ...except for the bizarre soft hyphen.
        }
        return false;
    }
    // Beyond Latin-1, every valid rune counts as printable, which saves
    // Go's tables of non-printable ranges.
    return utf8_valid_rune(r);
}

// append_escaped_rune appends r to dst, escaped if it is not printable.
static so_bytes append_escaped_rune(so_bytes dst, so_rune r) {
    if (r == '"' || r == '\\') {  // always backslashed
        return so_append(dst, '\\', (so_byte)r);
    }
    if (strconv_is_print(r)) return utf8_append_rune(dst, r);
    switch (r) {
        case '\a':
            return so_append(dst, '\\', 'a');
        case '\b':
            return so_append(dst, '\\', 'b');
        case '\f':
            return so_append(dst, '\\', 'f');
        case '\n':
            return so_append(dst, '\\', 'n');
        case '\r':
            return so_append(dst, '\\', 'r');
        case '\t':
            return so_append(dst, '\\', 't');
        case '\v':
            return so_append(dst, '\\', 'v');
    }
    if (r < ' ' || r == 0x7F) {
        return so_append(dst, '\\', 'x', (so_byte)lowerhex[r >> 4], (so_byte)lowerhex[r & 0xF]);
    }
    // Only Latin-1 runes are not printable here, so \u is enough.
    dst = so_append(dst, '\\', 'u');
    for (int s = 12; s >= 0; s -= 4) dst = so_append(dst, (so_byte)lowerhex[(r >> s) & 0xF]);
    return dst;
}

so_bytes strconv_append_quote(so_bytes dst, so_string s) {
    dst = so_append(dst, '"');
    for (so_int width = 0; s.len > 0; s = so_string_slice(s, width, s.len)) {
        so_rune r = utf8_decode_rune_in_string(s, &width);
        if (width == 1 && r == utf8_rune_error) {
            dst = so_append(dst, '\\', 'x', (so_byte)lowerhex[s.data[0] >> 4], (so_byte)lowerhex[s.data[0] & 0xF]);
            continue;
        }
        dst = append_escaped_rune(dst, r);
    }
    return so_append(dst, '"');
}

so_string strconv_quote(so_bytes dst, so_string s) {
    return so_bytes_string(strconv_append_quote(so_slice(dst, 0, 0), s));
}
