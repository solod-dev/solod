// Copyright 2010 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Durations, ported from Go 1.27's time.

#include "so/time/time.h"

// --- Formatting ---

// fmt_frac formats the fraction of v/10**prec (e.g., ".12345") into the tail
// of buf[:w], omitting trailing zeros, and the decimal point too when the
// fraction is 0. It returns the index where the output begins and stores
// v/10**prec in v.
static so_int fmt_frac(so_byte* buf, so_int w, uint64_t* v, so_int prec) {
    bool print = false;
    for (so_int i = 0; i < prec; i++) {
        uint64_t digit = *v % 10;
        print = print || digit != 0;
        if (print) buf[--w] = (so_byte)('0' + digit);
        *v /= 10;
    }
    if (print) buf[--w] = '.';
    return w;
}

// fmt_int formats v into the tail of buf[:w] and returns the index where the
// output begins.
static so_int fmt_int(so_byte* buf, so_int w, uint64_t v) {
    do {
        buf[--w] = (so_byte)('0' + v % 10);
        v /= 10;
    } while (v > 0);
    return w;
}

so_string time_duration_string(time_duration d, so_bytes dst) {
    so_byte buf[32];
    so_int w = (so_int)sizeof(buf);

    uint64_t u = (uint64_t)d;
    bool neg = d < 0;
    if (neg) u = 0 - u;

    if (u < (uint64_t)time_second) {
        // Use smaller units, like 1.2ms, so the leading digit is non-zero.
        buf[--w] = 's';
        if (u == 0) {
            buf[--w] = '0';
        } else {
            so_int prec;
            if (u < (uint64_t)time_microsecond) {
                prec = 0;
                buf[--w] = 'n';
            } else if (u < (uint64_t)time_millisecond) {
                // U+00B5 'µ' micro sign == 0xC2 0xB5.
                prec = 3;
                buf[--w] = 0xB5;
                buf[--w] = 0xC2;
            } else {
                prec = 6;
                buf[--w] = 'm';
            }
            w = fmt_frac(buf, w, &u, prec);
            w = fmt_int(buf, w, u);
        }
    } else {
        buf[--w] = 's';
        w = fmt_frac(buf, w, &u, 9);

        // u is now integer seconds.
        w = fmt_int(buf, w, u % 60);
        u /= 60;

        // u is now integer minutes.
        if (u > 0) {
            buf[--w] = 'm';
            w = fmt_int(buf, w, u % 60);
            u /= 60;

            // u is now integer hours. Stop at hours because days can be
            // different lengths.
            if (u > 0) {
                buf[--w] = 'h';
                w = fmt_int(buf, w, u);
            }
        }
    }

    if (neg) buf[--w] = '-';

    so_string s = {buf + w, (so_int)sizeof(buf) - w};
    return so_bytes_string(so_extend(so_slice(dst, 0, 0), s));
}

// --- Parsing ---

// leading_int consumes the leading digits of s[*i:] into x. It returns false
// on overflow.
static bool leading_int(so_string s, so_int* i, uint64_t* x) {
    *x = 0;
    for (; *i < s.len; (*i)++) {
        so_byte c = s.data[*i];
        if (c < '0' || c > '9') break;
        if (*x > (UINT64_C(1) << 63) / 10) return false;
        *x = *x * 10 + (c - '0');
        if (*x > (UINT64_C(1) << 63)) return false;
    }
    return true;
}

// leading_fraction consumes the leading digits of s[*i:] into x, as the
// fraction x/scale. Digits that would overflow are dropped.
static uint64_t leading_fraction(so_string s, so_int* i, double* scale) {
    uint64_t x = 0;
    *scale = 1;
    bool overflow = false;
    for (; *i < s.len; (*i)++) {
        so_byte c = s.data[*i];
        if (c < '0' || c > '9') break;
        if (overflow) continue;
        if (x > ((UINT64_C(1) << 63) - 1) / 10) {
            overflow = true;
            continue;
        }
        uint64_t y = x * 10 + (c - '0');
        if (y > (UINT64_C(1) << 63)) {
            overflow = true;
            continue;
        }
        x = y;
        *scale *= 10;
    }
    return x;
}

// unit_value returns the nanoseconds in the unit u, or 0 if u is unknown.
static uint64_t unit_value(so_string u) {
    static const struct {
        so_string name;
        uint64_t ns;
    } units[] = {
        {so_str("ns"), 1},
        {so_str("us"), 1000},
        {so_str("\xc2\xb5"
                "s"),
         1000},  // "µs" with U+00B5 micro sign
        {so_str("\xce\xbc"
                "s"),
         1000},  // "μs" with U+03BC Greek letter mu
        {so_str("ms"), 1000000},
        {so_str("s"), 1000000000},
        {so_str("m"), UINT64_C(60) * 1000000000},
        {so_str("h"), UINT64_C(3600) * 1000000000},
    };
    for (so_int i = 0; i < so_countof(units); i++) {
        if (so_string_eq(u, units[i].name)) return units[i].ns;
    }
    return 0;
}

static so_error* parse_error(time_duration* out) {
    *out = 0;
    return &time_err_parse;
}

so_error* time_parse_duration(so_string s, time_duration* out) {
    // [-+]?([0-9]*(\.[0-9]*)?[a-z]+)+
    uint64_t d = 0;
    bool neg = false;
    so_int i = 0;

    // Consume [-+]?
    if (s.len > 0 && (s.data[0] == '-' || s.data[0] == '+')) {
        neg = s.data[0] == '-';
        i++;
    }
    // Special case: if all that is left is "0", this is zero.
    if (s.len - i == 1 && s.data[i] == '0') {
        *out = 0;
        return NULL;
    }
    if (i == s.len) return parse_error(out);

    while (i < s.len) {
        // The next character must be [0-9.]
        so_byte c = s.data[i];
        if (!(c == '.' || ('0' <= c && c <= '9'))) return parse_error(out);

        // Consume [0-9]*
        so_int start = i;
        uint64_t v;
        if (!leading_int(s, &i, &v)) return parse_error(out);
        bool pre = i != start;  // whether we consumed anything before a period

        // Consume (\.[0-9]*)?
        uint64_t f = 0;
        double scale = 1;
        bool post = false;
        if (i < s.len && s.data[i] == '.') {
            i++;
            start = i;
            f = leading_fraction(s, &i, &scale);
            post = i != start;
        }
        if (!pre && !post) return parse_error(out);  // no digits (e.g. ".s")

        // Consume unit.
        start = i;
        for (; i < s.len; i++) {
            c = s.data[i];
            if (c == '.' || ('0' <= c && c <= '9')) break;
        }
        uint64_t unit = unit_value(so_string_slice(s, start, i));
        if (unit == 0) return parse_error(out);  // missing or unknown unit

        if (v > (UINT64_C(1) << 63) / unit) return parse_error(out);
        v *= unit;
        if (f > 0) {
            // A double is needed to be nanosecond accurate for fractions of
            // hours: f*unit/scale <= 3.6e12 (ns/h, h is the largest unit).
            v += (uint64_t)((double)f * ((double)unit / scale));
            if (v > (UINT64_C(1) << 63)) return parse_error(out);
        }
        d += v;
        if (d > (UINT64_C(1) << 63)) return parse_error(out);
    }
    if (neg) {
        *out = (time_duration)(0 - d);
        return NULL;
    }
    if (d > (uint64_t)INT64_MAX) return parse_error(out);
    *out = (time_duration)d;
    return NULL;
}

// --- Conversions ---

// The float conversions split the integer and fraction parts, so that
// converting the result back to an integer rounds the same way as an
// integer division would.

double time_duration_seconds(time_duration d) {
    time_duration s = d / time_second;
    time_duration ns = d % time_second;
    return (double)s + (double)ns / 1e9;
}

double time_duration_minutes(time_duration d) {
    time_duration m = d / time_minute;
    time_duration ns = d % time_minute;
    return (double)m + (double)ns / (60 * 1e9);
}

double time_duration_hours(time_duration d) {
    time_duration h = d / time_hour;
    time_duration ns = d % time_hour;
    return (double)h + (double)ns / (60 * 60 * 1e9);
}

// --- Rounding ---

time_duration time_duration_truncate(time_duration d, time_duration m) {
    if (m <= 0) return d;
    return d - d % m;
}

// less_than_half reports whether x+x < y without overflow, for x, y >= 0.
static bool less_than_half(time_duration x, time_duration y) {
    return (uint64_t)x + (uint64_t)x < (uint64_t)y;
}

time_duration time_duration_round(time_duration d, time_duration m) {
    if (m <= 0) return d;
    time_duration r = d % m;
    if (d < 0) {
        r = -r;
        if (less_than_half(r, m)) return d + r;
        time_duration d1 = (time_duration)((uint64_t)d - (uint64_t)m + (uint64_t)r);
        if (d1 < d) return d1;
        return INT64_MIN;  // overflow
    }
    if (less_than_half(r, m)) return d - r;
    time_duration d1 = (time_duration)((uint64_t)d + (uint64_t)m - (uint64_t)r);
    if (d1 > d) return d1;
    return INT64_MAX;  // overflow
}

time_duration time_duration_abs(time_duration d) {
    if (d >= 0) return d;
    if (d == INT64_MIN) return INT64_MAX;
    return -d;
}
