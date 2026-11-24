// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/utf8/utf8.h"

// Code points in the surrogate range are not valid for UTF-8.
#define surrogate_min 0xD800
#define surrogate_max 0xDFFF

#define t2 0xC0  // 0b11000000
#define t3 0xE0  // 0b11100000
#define t4 0xF0  // 0b11110000
#define tx 0x80  // 0b10000000

#define maskx 0x3F  // 0b00111111
#define mask2 0x1F  // 0b00011111
#define mask3 0x0F  // 0b00001111
#define mask4 0x07  // 0b00000111

#define rune1_max ((1 << 7) - 1)
#define rune2_max ((1 << 11) - 1)
#define rune3_max ((1 << 16) - 1)

// The default lowest and highest continuation byte.
#define locb 0x80
#define hicb 0xBF

// The first nibble is an index into accept_ranges or F for special one-byte
// cases. The second nibble is the rune length or the status for the special
// one-byte case.
enum {
    xx = 0xF1,  // invalid: size 1
    as = 0xF0,  // ASCII: size 1
    s1 = 0x02,  // accept 0, size 2
    s2 = 0x13,  // accept 1, size 3
    s3 = 0x03,  // accept 0, size 3
    s4 = 0x23,  // accept 2, size 3
    s5 = 0x34,  // accept 3, size 4
    s6 = 0x04,  // accept 0, size 4
    s7 = 0x44,  // accept 4, size 4
};

// first is information about the first byte in a UTF-8 sequence.
static const so_byte first[256] = {
    //   1   2   3   4   5   6   7   8   9   A   B   C   D   E   F
    as, as, as, as, as, as, as, as, as, as, as, as, as, as, as, as,  // 0x00-0x0F
    as, as, as, as, as, as, as, as, as, as, as, as, as, as, as, as,  // 0x10-0x1F
    as, as, as, as, as, as, as, as, as, as, as, as, as, as, as, as,  // 0x20-0x2F
    as, as, as, as, as, as, as, as, as, as, as, as, as, as, as, as,  // 0x30-0x3F
    as, as, as, as, as, as, as, as, as, as, as, as, as, as, as, as,  // 0x40-0x4F
    as, as, as, as, as, as, as, as, as, as, as, as, as, as, as, as,  // 0x50-0x5F
    as, as, as, as, as, as, as, as, as, as, as, as, as, as, as, as,  // 0x60-0x6F
    as, as, as, as, as, as, as, as, as, as, as, as, as, as, as, as,  // 0x70-0x7F
    //   1   2   3   4   5   6   7   8   9   A   B   C   D   E   F
    xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx,  // 0x80-0x8F
    xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx,  // 0x90-0x9F
    xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx,  // 0xA0-0xAF
    xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx,  // 0xB0-0xBF
    xx, xx, s1, s1, s1, s1, s1, s1, s1, s1, s1, s1, s1, s1, s1, s1,  // 0xC0-0xCF
    s1, s1, s1, s1, s1, s1, s1, s1, s1, s1, s1, s1, s1, s1, s1, s1,  // 0xD0-0xDF
    s2, s3, s3, s3, s3, s3, s3, s3, s3, s3, s3, s3, s3, s4, s3, s3,  // 0xE0-0xEF
    s5, s6, s6, s6, s7, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx, xx,  // 0xF0-0xFF
};

// accept_range gives the range of valid values for the second byte
// in a UTF-8 sequence.
typedef struct {
    so_byte lo;  // lowest value for second byte
    so_byte hi;  // highest value for second byte
} accept_range;

// accept_ranges has size 16 so that any first-nibble index is in bounds.
static const accept_range accept_ranges[16] = {
    [0] = {locb, hicb},
    [1] = {0xA0, hicb},
    [2] = {locb, 0x9F},
    [3] = {0x90, hicb},
    [4] = {locb, 0x8F},
};

// result stores size (if requested) and returns r.
static inline so_rune result(so_rune r, so_int n, so_int* size) {
    if (size != NULL) *size = n;
    return r;
}

bool utf8_full_rune_in_string(so_string s) {
    so_int n = s.len;
    if (n == 0) {
        return false;
    }
    so_byte x = first[s.data[0]];
    if (n >= (x & 7)) {
        return true;  // ASCII, invalid, or valid.
    }
    // Must be short or invalid.
    accept_range accept = accept_ranges[x >> 4];
    if (n > 1 && (s.data[1] < accept.lo || accept.hi < s.data[1])) {
        return true;
    } else if (n > 2 && (s.data[2] < locb || hicb < s.data[2])) {
        return true;
    }
    return false;
}

so_rune utf8_decode_rune_in_string(so_string s, so_int* size) {
    so_int n = s.len;
    if (n < 1) {
        return result(utf8_rune_error, 0, size);
    }
    so_byte s0 = s.data[0];
    so_byte x = first[s0];
    if (x == as) {
        return result(s0, 1, size);
    }
    if (x == xx) {
        return result(utf8_rune_error, 1, size);
    }
    so_int sz = x & 7;
    accept_range accept = accept_ranges[x >> 4];
    if (n < sz) {
        return result(utf8_rune_error, 1, size);
    }
    so_byte s1_ = s.data[1];
    if (s1_ < accept.lo || accept.hi < s1_) {
        return result(utf8_rune_error, 1, size);
    }
    if (sz == 2) {
        return result((so_rune)(s0 & mask2) << 6 | (so_rune)(s1_ & maskx), 2, size);
    }
    so_byte s2_ = s.data[2];
    if (s2_ < locb || hicb < s2_) {
        return result(utf8_rune_error, 1, size);
    }
    if (sz == 3) {
        so_rune r = (so_rune)(s0 & mask3) << 12 | (so_rune)(s1_ & maskx) << 6 | (so_rune)(s2_ & maskx);
        return result(r, 3, size);
    }
    so_byte s3_ = s.data[3];
    if (s3_ < locb || hicb < s3_) {
        return result(utf8_rune_error, 1, size);
    }
    so_rune r = (so_rune)(s0 & mask4) << 18 | (so_rune)(s1_ & maskx) << 12 | (so_rune)(s2_ & maskx) << 6 |
                (so_rune)(s3_ & maskx);
    return result(r, 4, size);
}

so_rune utf8_decode_last_rune_in_string(so_string s, so_int* size) {
    so_int end = s.len;
    if (end == 0) {
        return result(utf8_rune_error, 0, size);
    }
    so_int start = end - 1;
    so_rune r = s.data[start];
    if (r < utf8_rune_self) {
        return result(r, 1, size);
    }
    // Guard against O(n^2) behavior when traversing backwards through
    // strings with long sequences of invalid UTF-8.
    so_int lim = end - utf8_utf_max;
    if (lim < 0) lim = 0;
    for (start--; start >= lim; start--) {
        if (utf8_rune_start(s.data[start])) {
            break;
        }
    }
    if (start < 0) {
        start = 0;
    }
    so_int n;
    r = utf8_decode_rune_in_string(so_string_slice(s, start, end), &n);
    if (start + n != end) {
        return result(utf8_rune_error, 1, size);
    }
    return result(r, n, size);
}

so_int utf8_rune_len(so_rune r) {
    if (r < 0) {
        return -1;
    } else if (r <= rune1_max) {
        return 1;
    } else if (r <= rune2_max) {
        return 2;
    } else if (surrogate_min <= r && r <= surrogate_max) {
        return -1;
    } else if (r <= rune3_max) {
        return 3;
    } else if (r <= utf8_max_rune) {
        return 4;
    }
    return -1;
}

// encode writes the UTF-8 encoding of r into buf (at least utf8_utf_max bytes)
// and returns the number of bytes written.
static so_int encode(so_byte* buf, so_rune r) {
    // Negative values are erroneous. Making it unsigned addresses the problem.
    uint32_t i = (uint32_t)r;
    if (i <= rune1_max) {
        buf[0] = (so_byte)r;
        return 1;
    }
    if (i <= rune2_max) {
        buf[0] = t2 | (so_byte)(r >> 6);
        buf[1] = tx | ((so_byte)r & maskx);
        return 2;
    }
    if (i < surrogate_min || (surrogate_max < i && i <= rune3_max)) {
        buf[0] = t3 | (so_byte)(r >> 12);
        buf[1] = tx | ((so_byte)(r >> 6) & maskx);
        buf[2] = tx | ((so_byte)r & maskx);
        return 3;
    }
    if (i > rune3_max && i <= utf8_max_rune) {
        buf[0] = t4 | (so_byte)(r >> 18);
        buf[1] = tx | ((so_byte)(r >> 12) & maskx);
        buf[2] = tx | ((so_byte)(r >> 6) & maskx);
        buf[3] = tx | ((so_byte)r & maskx);
        return 4;
    }
    return encode(buf, utf8_rune_error);
}

so_int utf8_encode_rune(so_bytes p, so_rune r) {
    so_byte buf[utf8_utf_max];
    so_int n = encode(buf, r);
    so_assert(p.len >= n, "utf8_encode_rune: buffer too short");
    memcpy(p.data, buf, (size_t)n);
    return n;
}

so_bytes utf8_append_rune(so_bytes p, so_rune r) {
    so_byte buf[utf8_utf_max];
    so_int n = encode(buf, r);
    so_assert(p.cap - p.len >= n, "utf8_append_rune: out of capacity");
    memcpy(p.data + p.len, buf, (size_t)n);
    p.len += n;
    return p;
}

so_int utf8_rune_count_in_string(so_string s) {
    so_int n = 0;
    for (so_int i = 0; i < s.len; n++) {
        if (s.data[i] < utf8_rune_self) {
            i++;
            continue;
        }
        so_int size;
        utf8_decode_rune_in_string(so_string_slice(s, i, s.len), &size);
        i += size;
    }
    return n;
}

// hi_bits has the high bit of every byte set.
#define hi_bits 0x8080808080808080ull

// word reads 8 bytes starting at p.
static inline uint64_t word(const so_byte* p) {
    uint64_t w;
    memcpy(&w, p, sizeof(w));
    return w;
}

bool utf8_valid_string(so_string s) {
    const so_byte* p = s.data;
    so_int n = s.len;
    while (n > 0) {
        so_byte p0 = p[0];
        if (p0 < utf8_rune_self) {
            p++;
            n--;
            // If there's one ASCII byte, there are probably more.
            // Advance quickly through ASCII-only data, 8 bytes at a time.
            while (n >= 8 && (word(p) & hi_bits) == 0) {
                p += 8;
                n -= 8;
            }
            continue;
        }
        so_byte x = first[p0];
        so_int size = x & 7;
        accept_range accept = accept_ranges[x >> 4];
        switch (size) {
            case 2:
                if (n < 2 || p[1] < accept.lo || accept.hi < p[1]) {
                    return false;
                }
                break;
            case 3:
                if (n < 3 || p[1] < accept.lo || accept.hi < p[1] || p[2] < locb || hicb < p[2]) {
                    return false;
                }
                break;
            case 4:
                if (n < 4 || p[1] < accept.lo || accept.hi < p[1] || p[2] < locb || hicb < p[2] ||
                    p[3] < locb || hicb < p[3]) {
                    return false;
                }
                break;
            default:
                return false;  // illegal starter byte
        }
        p += size;
        n -= size;
    }
    return true;
}

bool utf8_valid_rune(so_rune r) {
    if (0 <= r && r < surrogate_min) {
        return true;
    }
    if (surrogate_max < r && r <= utf8_max_rune) {
        return true;
    }
    return false;
}

// --- []byte variants ---
// Wrapping bytes as a string is safe here
// because the functions are read-only.

bool utf8_full_rune(so_bytes p) {
    return utf8_full_rune_in_string(so_string_from_bytes(p));
}

so_rune utf8_decode_rune(so_bytes p, so_int* size) {
    return utf8_decode_rune_in_string(so_string_from_bytes(p), size);
}

so_rune utf8_decode_last_rune(so_bytes p, so_int* size) {
    return utf8_decode_last_rune_in_string(so_string_from_bytes(p), size);
}

so_int utf8_rune_count(so_bytes p) {
    return utf8_rune_count_in_string(so_string_from_bytes(p));
}

bool utf8_valid(so_bytes p) {
    return utf8_valid_string(so_string_from_bytes(p));
}
