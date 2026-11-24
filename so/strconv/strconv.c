// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/strconv/strconv.h"
#include "so/bits/bits.h"

so_error strconv_err_range = errors_new("strconv: value out of range");
so_error strconv_err_syntax = errors_new("strconv: invalid syntax");
so_error strconv_err_base = errors_new("strconv: invalid base");
so_error strconv_err_bit_size = errors_new("strconv: invalid bit size");

// int_size is the size of so_int in bits.
enum { int_size = (int)(sizeof(so_int) * 8) };

// --- Booleans ---

so_error* strconv_parse_bool(so_string s, bool* out) {
    static const so_string trues[] = {so_str("1"), so_str("t"), so_str("T"),
                                      so_str("true"), so_str("TRUE"), so_str("True")};
    static const so_string falses[] = {so_str("0"), so_str("f"), so_str("F"),
                                       so_str("false"), so_str("FALSE"), so_str("False")};
    if (out != NULL) *out = false;
    for (so_int i = 0; i < so_countof(trues); i++) {
        if (so_string_eq(s, trues[i])) {
            if (out != NULL) *out = true;
            return NULL;
        }
        if (so_string_eq(s, falses[i])) return NULL;
    }
    return &strconv_err_syntax;
}

so_string strconv_format_bool(bool b) {
    return b ? so_str("true") : so_str("false");
}

so_bytes strconv_append_bool(so_bytes dst, bool b) {
    return so_extend(dst, strconv_format_bool(b));
}

// --- Integer parsing ---

// lower(c) is a lower-case letter if and only if c is either that lower-case
// letter or the equivalent upper-case letter. Instead of writing
// c == 'x' || c == 'X' one can write lower(c) == 'x'. Note that lower of
// non-letters can produce other non-letters.
static inline so_byte lower(so_byte c) {
    return c | ('x' - 'X');
}

// strconv_underscore_ok reports whether the underscores in s are allowed.
// Checking them in this one function lets all the parsers skip over them
// simply. Underscore must appear only between digits or between a base prefix
// and a digit. Private, shared with float.c.
bool strconv_underscore_ok(so_string s) {
    // saw tracks the last character (class) we saw:
    // ^ for beginning of number,
    // 0 for a digit or base prefix,
    // _ for an underscore,
    // ! for none of the above.
    char saw = '^';
    so_int i = 0;

    // Optional sign.
    if (s.len >= 1 && (s.data[0] == '-' || s.data[0] == '+')) {
        s = so_string_slice(s, 1, s.len);
    }

    // Optional base prefix.
    bool hex = false;
    if (s.len >= 2 && s.data[0] == '0' &&
        (lower(s.data[1]) == 'b' || lower(s.data[1]) == 'o' || lower(s.data[1]) == 'x')) {
        i = 2;
        saw = '0';  // base prefix counts as a digit for "underscore as digit separator"
        hex = lower(s.data[1]) == 'x';
    }

    // Number proper.
    for (; i < s.len; i++) {
        so_byte c = s.data[i];
        // Digits are always okay.
        if (('0' <= c && c <= '9') || (hex && 'a' <= lower(c) && lower(c) <= 'f')) {
            saw = '0';
            continue;
        }
        // Underscore must follow digit.
        if (c == '_') {
            if (saw != '0') return false;
            saw = '_';
            continue;
        }
        // Underscore must also be followed by digit.
        if (saw == '_') return false;
        // Saw non-digit, non-underscore.
        saw = '!';
    }
    return saw != '_';
}

// parse_uint implements strconv_parse_uint, always storing the result in out.
static so_error* parse_uint(so_string s, so_int base, so_int bit_size, uint64_t* out) {
    *out = 0;
    if (s.len == 0) return &strconv_err_syntax;

    bool base0 = base == 0;
    so_string s0 = s;
    if (base == 0) {
        // Look for octal, hex prefix.
        base = 10;
        if (s.data[0] == '0') {
            if (s.len >= 3 && lower(s.data[1]) == 'b') {
                base = 2;
                s = so_string_slice(s, 2, s.len);
            } else if (s.len >= 3 && lower(s.data[1]) == 'o') {
                base = 8;
                s = so_string_slice(s, 2, s.len);
            } else if (s.len >= 3 && lower(s.data[1]) == 'x') {
                base = 16;
                s = so_string_slice(s, 2, s.len);
            } else {
                base = 8;
                s = so_string_slice(s, 1, s.len);
            }
        }
    } else if (base < 2 || base > 36) {
        return &strconv_err_base;
    }

    if (bit_size == 0) {
        bit_size = int_size;
    } else if (bit_size < 0 || bit_size > 64) {
        return &strconv_err_bit_size;
    }

    // cutoff is the smallest number such that cutoff*base > UINT64_MAX.
    uint64_t cutoff = UINT64_MAX / (uint64_t)base + 1;
    uint64_t max_val = ((uint64_t)1 << (bit_size - 1) << 1) - 1;

    bool underscores = false;
    uint64_t n = 0;
    for (so_int i = 0; i < s.len; i++) {
        so_byte c = s.data[i];
        so_byte d;
        if (c == '_' && base0) {
            underscores = true;
            continue;
        } else if ('0' <= c && c <= '9') {
            d = c - '0';
        } else if ('a' <= lower(c) && lower(c) <= 'z') {
            d = lower(c) - 'a' + 10;
        } else {
            return &strconv_err_syntax;
        }

        if (d >= base) return &strconv_err_syntax;

        if (n >= cutoff) {
            // n*base overflows
            *out = max_val;
            return &strconv_err_range;
        }
        n *= (uint64_t)base;

        uint64_t n1 = n + d;
        if (n1 < n || n1 > max_val) {
            // n+d overflows
            *out = max_val;
            return &strconv_err_range;
        }
        n = n1;
    }

    if (underscores && !strconv_underscore_ok(s0)) return &strconv_err_syntax;

    *out = n;
    return NULL;
}

so_error* strconv_parse_uint(so_string s, so_int base, so_int bit_size, uint64_t* out) {
    uint64_t n;
    so_error* err = parse_uint(s, base, bit_size, &n);
    if (out != NULL) *out = n;
    return err;
}

// parse_int implements strconv_parse_int, always storing the result in out.
static so_error* parse_int(so_string s, so_int base, so_int bit_size, int64_t* out) {
    *out = 0;
    if (s.len == 0) return &strconv_err_syntax;

    // Pick off leading sign.
    bool neg = false;
    if (s.data[0] == '+') {
        s = so_string_slice(s, 1, s.len);
    } else if (s.data[0] == '-') {
        s = so_string_slice(s, 1, s.len);
        neg = true;
    }

    // Convert unsigned and check range.
    uint64_t un;
    so_error* err = parse_uint(s, base, bit_size, &un);
    if (err != NULL && err != &strconv_err_range) return err;

    if (bit_size == 0) bit_size = int_size;

    // The magnitude of the smallest value is cutoff, which needs no
    // conversion of an out-of-range unsigned value to int64_t: -(un-1)-1.
    uint64_t cutoff = (uint64_t)1 << (bit_size - 1);
    if (!neg && un >= cutoff) {
        *out = (int64_t)(cutoff - 1);
        return &strconv_err_range;
    }
    if (neg && un > cutoff) {
        *out = -(int64_t)(cutoff - 1) - 1;
        return &strconv_err_range;
    }
    if (neg && un > 0) {
        *out = -(int64_t)(un - 1) - 1;
    } else {
        *out = (int64_t)un;
    }
    return NULL;
}

so_error* strconv_parse_int(so_string s, so_int base, so_int bit_size, int64_t* out) {
    int64_t n;
    so_error* err = parse_int(s, base, bit_size, &n);
    if (out != NULL) *out = n;
    return err;
}

so_error* strconv_atoi(so_string s, so_int* out) {
    if (0 < s.len && s.len < (int_size == 32 ? 10 : 19)) {
        // Fast path for small integers that fit so_int.
        so_string s0 = s;
        if (s.data[0] == '-' || s.data[0] == '+') {
            s = so_string_slice(s, 1, s.len);
            if (s.len < 1) {
                if (out != NULL) *out = 0;
                return &strconv_err_syntax;
            }
        }

        so_int n = 0;
        for (so_int i = 0; i < s.len; i++) {
            so_byte ch = s.data[i] - '0';
            if (ch > 9) {
                if (out != NULL) *out = 0;
                return &strconv_err_syntax;
            }
            n = n * 10 + ch;
        }
        if (s0.data[0] == '-') n = -n;
        if (out != NULL) *out = n;
        return NULL;
    }

    // Slow path for invalid, big, or underscored integers.
    int64_t i64;
    so_error* err = parse_int(s, 10, 0, &i64);
    if (out != NULL) *out = (so_int)i64;
    return err;
}

// --- Integer formatting ---

static const char digits[] = "0123456789abcdefghijklmnopqrstuvwxyz";

// smalls is the formatting of 00..99 concatenated.
static const char smalls[] =
    "00010203040506070809"
    "10111213141516171819"
    "20212223242526272829"
    "30313233343536373839"
    "40414243444546474849"
    "50515253545556575859"
    "60616263646566676869"
    "70717273747576777879"
    "80818283848586878889"
    "90919293949596979899";

// format_base10 formats the decimal representation of u into the tail of
// a[0:n] and returns the offset of the first byte written.
static so_int format_base10(so_byte* a, so_int n, uint64_t u) {
    // Split into 9-digit chunks that fit in uint32_t and convert each chunk
    // using 32-bit math instead of 64-bit math. The obvious way to write the
    // outer loop is "while u >= 1000000000", but most numbers are small, so
    // the setup for the comparison is usually pure overhead. Instead, we
    // approximate it by u>>29 != 0, which is usually faster and good enough.
    so_int i = n;
    while (u >> 29 != 0) {
        uint32_t lo = (uint32_t)(u % 1000000000);
        u /= 1000000000;

        // Convert 9 digits.
        for (int k = 0; k < 4; k++) {
            uint32_t dd = (lo % 100) * 2;
            lo /= 100;
            i -= 2;
            a[i + 0] = smalls[dd + 0];
            a[i + 1] = smalls[dd + 1];
        }
        i--;
        a[i] = smalls[lo * 2 + 1];

        // Since we used u>>29 != 0, u/1000000000 might be 0, so we might be
        // done. (If u is now 0, then at the start we had 2²⁹ ≤ u < 10⁹, so
        // it was still correct to write 9 digits; we have not written any
        // leading zeros.)
        if (u == 0) return i;
    }

    // Convert final chunk, at most 9 digits.
    uint32_t lo = (uint32_t)u;
    while (lo >= 100) {
        uint32_t dd = (lo % 100) * 2;
        lo /= 100;
        i -= 2;
        a[i + 0] = smalls[dd + 0];
        a[i + 1] = smalls[dd + 1];
    }
    i--;
    uint32_t dd = lo * 2;
    a[i] = smalls[dd + 1];
    if (lo >= 10) {
        i--;
        a[i] = smalls[dd + 0];
    }
    return i;
}

// format_bits formats u in the given base into the tail of a[0:n] and
// returns the offset of the first byte written.
static so_int format_bits(so_byte* a, so_int n, uint64_t u, so_int base) {
    so_int i = n;
    if ((base & (base - 1)) == 0) {
        // Use shifts and masks instead of / and %.
        so_int shift = bits_trailing_zeros((so_uint)base);
        uint64_t m = (uint64_t)base - 1;
        while (u >= (uint64_t)base) {
            a[--i] = digits[u & m];
            u >>= shift;
        }
    } else {
        while (u >= (uint64_t)base) {
            // Avoid r = u % base in addition to q = u / base, since 64-bit
            // division is a runtime call on 32-bit machines.
            uint64_t q = u / (uint64_t)base;
            a[--i] = digits[u - q * (uint64_t)base];
            u = q;
        }
    }
    // u < base
    a[--i] = digits[u];
    return i;
}

// append_number appends u in the given base to dst, preceded by
// a minus sign if neg is set.
static so_bytes append_number(so_bytes dst, uint64_t u, so_int base, bool neg) {
    if (base < 2 || base > 36) so_panic("strconv: illegal append_int/format_int base");
    so_byte a[64 + 1];  // +1 for sign of 64-bit value in base 2
    so_int n = so_countof(a);
    so_int i;
    if (base == 10) {
        i = format_base10(a, n, u);
    } else {
        i = format_bits(a, n, u, base);
    }
    if (neg) a[--i] = '-';
    return so_extend(dst, ((so_string){a + i, n - i}));
}

so_bytes strconv_append_uint(so_bytes dst, uint64_t i, so_int base) {
    return append_number(dst, i, base, false);
}

so_bytes strconv_append_int(so_bytes dst, int64_t i, so_int base) {
    // Negate in unsigned arithmetic: -INT64_MIN overflows int64_t.
    uint64_t u = (uint64_t)i;
    if (i < 0) u = -u;
    return append_number(dst, u, base, i < 0);
}

so_string strconv_format_uint(so_bytes dst, uint64_t i, so_int base) {
    return so_string_from_bytes(strconv_append_uint(so_slice(dst, 0, 0), i, base));
}

so_string strconv_format_int(so_bytes dst, int64_t i, so_int base) {
    return so_string_from_bytes(strconv_append_int(so_slice(dst, 0, 0), i, base));
}

so_string strconv_itoa(so_bytes dst, so_int i) {
    return strconv_format_int(dst, i, 10);
}
