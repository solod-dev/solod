// Copyright 2010 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Formatting and parsing of the supported layouts, ported from Go 1.27's
// time. Each layout behaves exactly like the same layout in Go, including
// the leniency of Go's parser (a one-digit hour, a fractional second after
// any seconds field, either '.' or ',' before the fraction, and so on).

#include "so/time/time.h"

so_error time_err_parse = errors_new("time: cannot parse");

void time_civil(time_time t, int64_t* year, so_int* month, so_int* day, so_int* hour, so_int* min, so_int* sec);  // in time.c
time_time time_from_civil(int64_t year, int64_t month, int64_t day, int64_t hour, int64_t min, int64_t sec,
                          int64_t nsec, time_offset off);  // in time.c

// --- Layouts ---

// layout describes one of the supported layouts: an optional date
// ("2006-01-02"), an optional clock ("15:04:05") with an optional fraction
// (".999999999"), and an optional zone ("Z07:00"). sep separates the date
// from the clock.
typedef struct {
    so_string str;
    bool date;
    char sep;
    bool clock;
    bool nano;
    bool zone;
} layout;

static const layout* find_layout(so_string s) {
    static const layout layouts[] = {
        {time_rfc3339, true, 'T', true, false, true},
        {time_rfc3339_nano, true, 'T', true, true, true},
        {time_date_time, true, ' ', true, false, false},
        {time_date_only, true, 0, false, false, false},
        {time_time_only, false, 0, true, false, false},
    };
    for (so_int i = 0; i < so_countof(layouts); i++) {
        if (so_string_eq(s, layouts[i].str)) return &layouts[i];
    }
    so_panic("time: unsupported layout");
}

// --- Formatting ---

// append_int writes x into buf at n, zero-padded to width digits (after
// the sign for a negative x), and returns the new length.
static so_int append_int(so_byte* buf, so_int n, int64_t x, so_int width) {
    uint64_t u = (uint64_t)x;
    if (x < 0) {
        buf[n++] = '-';
        u = 0 - u;
    }
    so_byte digits[20];
    so_int w = (so_int)sizeof(digits);
    do {
        digits[--w] = (so_byte)('0' + u % 10);
        u /= 10;
    } while (u > 0);
    for (so_int pad = width - ((so_int)sizeof(digits) - w); pad > 0; pad--) buf[n++] = '0';
    while (w < (so_int)sizeof(digits)) buf[n++] = digits[w++];
    return n;
}

so_string time_time_format(time_time t, so_bytes dst, so_string layout_str) {
    const layout* l = find_layout(layout_str);
    int64_t year;
    so_int month, day, hour, min, sec;
    time_civil(t, &year, &month, &day, &hour, &min, &sec);

    so_byte buf[64];
    so_int n = 0;
    if (l->date) {
        n = append_int(buf, n, year, 4);
        buf[n++] = '-';
        n = append_int(buf, n, month, 2);
        buf[n++] = '-';
        n = append_int(buf, n, day, 2);
    }
    if (l->sep) buf[n++] = (so_byte)l->sep;
    if (l->clock) {
        n = append_int(buf, n, hour, 2);
        buf[n++] = ':';
        n = append_int(buf, n, min, 2);
        buf[n++] = ':';
        n = append_int(buf, n, sec, 2);
    }
    so_int nsec = time_time_nanosecond(t);
    if (l->nano && nsec != 0) {
        // Up to 9 digits, without trailing zeros.
        buf[n++] = '.';
        n = append_int(buf, n, nsec, 9);
        while (buf[n - 1] == '0') n--;
    }
    if (l->zone) {
        if (t.off == 0) {
            buf[n++] = 'Z';
        } else {
            // Seconds of the offset are dropped.
            int64_t zone = t.off / 60;
            buf[n++] = zone < 0 ? '-' : '+';
            if (zone < 0) zone = -zone;
            n = append_int(buf, n, zone / 60, 2);
            buf[n++] = ':';
            n = append_int(buf, n, zone % 60, 2);
        }
    }

    so_string s = {buf, n};
    return so_bytes_string(so_extend(so_slice(dst, 0, 0), s));
}

// --- Parsing ---

// parser reads value from position i. A failed read sets ok to false, after
// which every read fails.
typedef struct {
    so_string value;
    so_int i;
    bool ok;
} parser;

static bool is_digit(parser* p, so_int i) {
    return p->i + i < p->value.len && '0' <= p->value.data[p->i + i] && p->value.data[p->i + i] <= '9';
}

static so_int digit(parser* p, so_int i) {
    return p->value.data[p->i + i] - '0';
}

// expect reads the byte c.
static void expect(parser* p, char c) {
    if (p->ok && p->i < p->value.len && p->value.data[p->i] == c) {
        p->i++;
    } else {
        p->ok = false;
    }
}

// num reads a 2-digit number in [lo, hi]. If fixed is false, a single digit
// will do.
static so_int num(parser* p, bool fixed, so_int lo, so_int hi) {
    if (!p->ok || !is_digit(p, 0)) {
        p->ok = false;
        return 0;
    }
    so_int x = digit(p, 0);
    if (is_digit(p, 1)) {
        x = x * 10 + digit(p, 1);
        p->i += 2;
    } else if (fixed) {
        p->ok = false;
        return 0;
    } else {
        p->i++;
    }
    if (x < lo || x > hi) p->ok = false;
    return x;
}

// year reads a 4-digit year.
static so_int year(parser* p) {
    so_int x = 0;
    for (so_int k = 0; k < 4; k++) {
        if (!p->ok || !is_digit(p, k)) {
            p->ok = false;
            return 0;
        }
        x = x * 10 + digit(p, k);
    }
    p->i += 4;
    return x;
}

// fraction reads an optional fractional second, such as ".5" or ",123",
// and returns it in nanoseconds. Digits past the ninth are dropped.
static so_int fraction(parser* p) {
    if (!p->ok || p->i >= p->value.len || !is_digit(p, 1)) return 0;
    so_byte c = p->value.data[p->i];
    if (c != '.' && c != ',') return 0;
    p->i++;
    so_int ns = 0;
    so_int k = 0;
    for (; is_digit(p, 0); p->i++, k++) {
        if (k < 9) ns = ns * 10 + digit(p, 0);
    }
    for (; k < 9; k++) ns *= 10;
    return ns;
}

// zone reads "Z" or an offset "+hh:mm" or "-hh:mm" in seconds.
static time_offset zone(parser* p) {
    if (!p->ok) return 0;
    if (p->i < p->value.len && p->value.data[p->i] == 'Z') {
        p->i++;
        return 0;
    }
    if (p->value.len - p->i < 6) {
        p->ok = false;
        return 0;
    }
    so_byte sign = p->value.data[p->i];
    if (sign != '+' && sign != '-') {
        p->ok = false;
        return 0;
    }
    p->i++;
    // Like Go, accept offsets of 24 hours and 60 minutes.
    so_int hr = num(p, true, 0, 24);
    expect(p, ':');
    so_int mm = num(p, true, 0, 60);
    time_offset off = (time_offset)((hr * 60 + mm) * 60);
    return sign == '-' ? -off : off;
}

static bool is_leap(so_int year) {
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

static so_int days_in(so_int month, so_int year) {
    if (month == time_february) return is_leap(year) ? 29 : 28;
    return 30 + ((month + (month >> 3)) & 1);
}

so_error* time_parse(so_string layout_str, so_string value, time_time* out) {
    const layout* l = find_layout(layout_str);
    parser p = {value, 0, true};
    so_int y = 0, month = time_january, day = 1;
    so_int hour = 0, min = 0, sec = 0, nsec = 0;
    time_offset off = time_utc;

    if (l->date) {
        y = year(&p);
        expect(&p, '-');
        month = num(&p, true, 1, 12);
        expect(&p, '-');
        day = num(&p, true, 0, 99);  // checked below
    }
    if (l->sep == ' ') {
        // A space in the layout matches one or more spaces.
        expect(&p, ' ');
        while (p.i < value.len && value.data[p.i] == ' ') p.i++;
    } else if (l->sep) {
        expect(&p, l->sep);
    }
    if (l->clock) {
        hour = num(&p, false, 0, 23);
        expect(&p, ':');
        min = num(&p, true, 0, 59);
        expect(&p, ':');
        sec = num(&p, true, 0, 59);
        nsec = fraction(&p);
    }
    if (l->zone) {
        off = zone(&p);
    }

    if (!p.ok || p.i != value.len || day < 1 || day > days_in(month, y)) {
        *out = (time_time){0};
        return &time_err_parse;
    }
    *out = time_from_civil(y, month, day, hour, min, sec, nsec, off);
    return NULL;
}
