// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Times and calendar computations, ported from Go 1.27's time.
//
// Time representation
//
// A time is the pair (wall, ext) from Go's time.Time. From high to low bit,
// wall holds a 1-bit flag (has_mono), a 33-bit seconds field and a 30-bit
// nanoseconds field (always in [0, 999999999]). If has_mono is 0, the 33-bit
// field is zero and ext holds the signed seconds since January 1, year 1
// ("internal" time). If has_mono is 1, the 33-bit field holds the unsigned
// seconds since January 1, 1885, and ext holds the monotonic clock reading
// in nanoseconds.
//
// Calendar computations
//
// The presentation functions (year, month, hour and so on) work on
// "absolute" times: unsigned seconds since March 1 of the year
// -292277022400. This epoch is early enough that all useful times are
// positive, so division rounds down without adjustments. It is 0 mod 400
// years and starts in March, which keeps the leap day at the end of each
// year and makes the calendar math branch-free.
//
// The date math is from Cassio Neri and Lorenz Schneider, "Euclidean affine
// functions and their application to calendar algorithms," SP&E 2023
// (https://doi.org/10.1002/spe.3172). Go's src/time/time.go explains the
// derivation of the constants in detail.
//
// C does not define a signed overflow, and Go's time relies on wraparound in
// a few places, so those computations run in uint64_t.

#include "so/time/time.h"

#define seconds_per_minute 60
#define seconds_per_hour (60 * seconds_per_minute)
#define seconds_per_day (24 * seconds_per_hour)

// Days from March 1 through the end of the year.
#define march_thru_december (31 + 30 + 31 + 30 + 31 + 31 + 30 + 31 + 30 + 31)

// The number of years from the absolute epoch to year 0. It must be 0 mod 400.
#define absolute_years INT64_C(292277022400)

// Offsets between the internal (year 1), absolute and Unix epochs, in seconds.
#define absolute_to_internal (-(absolute_years * 146097 / 400 + march_thru_december) * seconds_per_day)
#define internal_to_absolute (-absolute_to_internal)
#define unix_to_internal ((int64_t)(1969 * 365 + 1969 / 4 - 1969 / 100 + 1969 / 400) * seconds_per_day)
#define internal_to_unix (-unix_to_internal)
#define absolute_to_unix (absolute_to_internal + internal_to_unix)
#define unix_to_absolute (unix_to_internal + internal_to_absolute)
#define wall_to_internal ((int64_t)(1884 * 365 + 1884 / 4 - 1884 / 100 + 1884 / 400) * seconds_per_day)

#define has_mono (UINT64_C(1) << 63)
#define nsec_mask ((UINT64_C(1) << 30) - 1)
#define nsec_shift 30

#define min_duration INT64_MIN
#define max_duration INT64_MAX

// --- Wall and monotonic readings ---

static int32_t get_nsec(time_time t) {
    return (int32_t)(t.wall & nsec_mask);
}

// sec returns the seconds since January 1, year 1.
static int64_t get_sec(time_time t) {
    if (t.wall & has_mono) {
        return wall_to_internal + (int64_t)((t.wall << 1) >> (nsec_shift + 1));
    }
    return t.ext;
}

// unix_sec returns the seconds since January 1, 1970.
static int64_t unix_sec(time_time t) {
    return (int64_t)((uint64_t)get_sec(t) + (uint64_t)internal_to_unix);
}

static time_time strip_mono(time_time t) {
    if (t.wall & has_mono) {
        t.ext = get_sec(t);
        t.wall &= nsec_mask;
    }
    return t;
}

// unix_time returns the UTC time for Unix seconds and nanoseconds in
// [0, 999999999].
static time_time unix_time(int64_t sec, int32_t nsec) {
    return (time_time){(uint64_t)nsec, (int64_t)((uint64_t)sec + (uint64_t)unix_to_internal), time_utc};
}

// add_sec adds d seconds to t.
static time_time add_sec(time_time t, int64_t d) {
    if (t.wall & has_mono) {
        int64_t s = (int64_t)((t.wall << 1) >> (nsec_shift + 1));
        // Both terms fit in 33 bits or d is large; compare without overflow.
        if (d >= -s && d <= INT64_C(8589934591) - s) {  // 1<<33 - 1
            uint64_t ds = (uint64_t)(s + d);
            t.wall = (t.wall & nsec_mask) | (ds << nsec_shift) | has_mono;
            return t;
        }
        // The wall seconds are out of range for the packed field.
        t = strip_mono(t);
    }
    int64_t sum = (int64_t)((uint64_t)t.ext + (uint64_t)d);
    if ((sum > t.ext) == (d > 0)) {
        t.ext = sum;
    } else if (d > 0) {
        t.ext = INT64_MAX;
    } else {
        t.ext = -INT64_MAX;
    }
    return t;
}

// --- Absolute calendar ---

// abs_sec returns t as absolute seconds, presented at its offset.
static uint64_t abs_sec(time_time t) {
    return (uint64_t)unix_sec(t) + (uint64_t)(int64_t)t.off + (uint64_t)unix_to_absolute;
}

// abs_split is absolute days split into century, year within the century,
// and day within the (March-based) year.
typedef struct {
    uint64_t century;
    so_int cyear;
    so_int ayday;
} abs_split;

static abs_split split_days(uint64_t days) {
    uint64_t d = 4 * days + 3;
    uint64_t century = d / 146097;
    uint32_t cd = (uint32_t)(d % 146097) | 3;
    uint64_t prod = UINT64_C(2939745) * cd;
    uint32_t hi = (uint32_t)(prod >> 32);
    uint32_t lo = (uint32_t)prod;
    return (abs_split){century, (so_int)hi, (so_int)(lo / 2939745 / 4)};
}

static so_int jan_feb(so_int ayday) {
    return ayday >= march_thru_december;
}

static int64_t split_year(abs_split s) {
    return (int64_t)(s.century * 100 - (uint64_t)absolute_years) + s.cyear + jan_feb(s.ayday);
}

static so_int split_leap(abs_split s) {
    return (s.cyear % 4 == 0) & ((s.cyear != 0) | (s.century % 4 == 0));
}

// split_yday returns the standard 1-based day of the year.
static so_int split_yday(abs_split s) {
    so_int jf = jan_feb(s.ayday);
    return s.ayday + (1 + 31 + 28) + (split_leap(s) & ~jf) - 365 * jf;
}

// split_month_day returns the standard month and 1-based day of the month.
static void split_month_day(abs_split s, so_int* month, so_int* day) {
    uint32_t d = 2141 * (uint32_t)s.ayday + 197913;
    *month = (so_int)(d >> 16) - 12 * jan_feb(s.ayday);
    *day = 1 + (so_int)((d & 0xFFFF) / 2141);
}

static time_weekday days_weekday(uint64_t days) {
    // March 1 of the absolute year, like March 1 of 2000, was a Wednesday.
    return (time_weekday)((days + time_wednesday) % 7);
}

// date_to_abs_days returns the absolute days of a date with month in
// [1, 12]. The day can be out of range, and in particular negative.
static uint64_t date_to_abs_days(int64_t year, so_int month, int64_t day) {
    uint32_t amonth = (uint32_t)month;
    uint32_t jf = amonth < 3;
    amonth += 12 * jf;
    uint64_t y = (uint64_t)year - jf + (uint64_t)absolute_years;
    uint32_t ayday = (979 * amonth - 2919) >> 5;
    uint64_t century = y / 100;
    uint32_t cyear = (uint32_t)(y % 100);
    uint32_t cday = 1461 * cyear / 4;
    uint64_t centurydays = 146097 * century / 4;
    return centurydays + (uint64_t)(cday + ayday) + (uint64_t)day - 1;
}

// --- Internal helpers for format.c ---

// time__civil returns the date and clock of t at its offset, with a year
// that is exact for every time.
void time__civil(time_time t, int64_t* year, so_int* month, so_int* day, so_int* hour, so_int* min, so_int* sec) {
    uint64_t abs = abs_sec(t);
    abs_split s = split_days(abs / seconds_per_day);
    *year = split_year(s);
    split_month_day(s, month, day);
    so_int sd = (so_int)(abs % seconds_per_day);
    *hour = sd / seconds_per_hour;
    *min = sd % seconds_per_hour / seconds_per_minute;
    *sec = sd % seconds_per_minute;
}

// norm returns (hi, lo) normalized so that hi*base + lo is unchanged and
// 0 <= lo < base.
static void norm(int64_t* hi, int64_t* lo, int64_t base) {
    // Like Go's int arithmetic, hi wraps around on overflow.
    if (*lo < 0) {
        int64_t n = ~*lo / base + 1;  // ~lo == -lo-1, without overflow
        *hi = (int64_t)((uint64_t)*hi - (uint64_t)n);
        *lo = (int64_t)((uint64_t)*lo + (uint64_t)n * (uint64_t)base);
    }
    if (*lo >= base) {
        int64_t n = *lo / base;
        *hi = (int64_t)((uint64_t)*hi + (uint64_t)n);
        *lo -= n * base;
    }
}

// time__from_civil is time_date with 64-bit fields.
time_time time__from_civil(int64_t year, int64_t month, int64_t day, int64_t hour, int64_t min, int64_t sec,
                           int64_t nsec, time_offset off) {
    // Normalize month, overflowing into year.
    int64_t m = (int64_t)((uint64_t)month - 1);
    norm(&year, &m, 12);

    // Normalize nsec, sec, min, hour, overflowing into day.
    norm(&sec, &nsec, 1000000000);
    norm(&min, &sec, 60);
    norm(&hour, &min, 60);
    norm(&day, &hour, 24);

    uint64_t usec = date_to_abs_days(year, (so_int)m + 1, day) * seconds_per_day +
                    (uint64_t)(hour * seconds_per_hour + min * seconds_per_minute + sec) +
                    (uint64_t)absolute_to_unix - (uint64_t)(int64_t)off;
    time_time t = unix_time((int64_t)usec, (int32_t)nsec);
    t.off = off;
    return t;
}

// --- Construction ---

time_time time_now(void) {
    int64_t s;
    int32_t ns;
    so_time_wall(&s, &ns);
    int64_t mono = so_time_mono();
    uint64_t isec = (uint64_t)s + (uint64_t)unix_to_internal;
    if (mono == 0) {
        return (time_time){(uint64_t)ns, (int64_t)isec, time_utc};
    }
    uint64_t wsec = isec - (uint64_t)wall_to_internal;
    if ((wsec >> 33) != 0) {
        // The seconds overflow the 33 bits available with a monotonic
        // reading. This will be true after March 16, 2157.
        return (time_time){(uint64_t)ns, (int64_t)isec, time_utc};
    }
    return (time_time){has_mono | (wsec << nsec_shift) | (uint64_t)ns, mono, time_utc};
}

time_time time_date(so_int year, time_month month, so_int day, so_int hour, so_int min, so_int sec, so_int nsec,
                    time_offset off) {
    return time__from_civil(year, month, day, hour, min, sec, nsec, off);
}

time_time time_unix(int64_t sec, int64_t nsec) {
    if (nsec < 0 || nsec >= 1000000000) {
        int64_t n = nsec / 1000000000;
        sec += n;
        nsec -= n * 1000000000;
        if (nsec < 0) {
            nsec += 1000000000;
            sec--;
        }
    }
    return unix_time(sec, (int32_t)nsec);
}

time_time time_unix_milli(int64_t msec) {
    return time_unix(msec / 1000, (msec % 1000) * 1000000);
}

time_time time_unix_micro(int64_t usec) {
    return time_unix(usec / 1000000, (usec % 1000000) * 1000);
}

// --- Offset ---

time_offset time_time_offset(time_time t) {
    return t.off;
}

time_time time_time_in(time_time t, time_offset off) {
    t = strip_mono(t);
    t.off = off;
    return t;
}

// --- Calendar ---

void time_time_date(time_time t, so_int* year, time_month* month, so_int* day) {
    abs_split s = split_days(abs_sec(t) / seconds_per_day);
    so_int m, d;
    split_month_day(s, &m, &d);
    if (year) *year = (so_int)split_year(s);
    if (month) *month = m;
    if (day) *day = d;
}

void time_time_clock(time_time t, so_int* hour, so_int* min, so_int* sec) {
    so_int sd = (so_int)(abs_sec(t) % seconds_per_day);
    if (hour) *hour = sd / seconds_per_hour;
    if (min) *min = sd % seconds_per_hour / seconds_per_minute;
    if (sec) *sec = sd % seconds_per_minute;
}

so_int time_time_year(time_time t) {
    return (so_int)split_year(split_days(abs_sec(t) / seconds_per_day));
}

time_month time_time_month(time_time t) {
    so_int m, d;
    split_month_day(split_days(abs_sec(t) / seconds_per_day), &m, &d);
    return m;
}

so_int time_time_day(time_time t) {
    so_int m, d;
    split_month_day(split_days(abs_sec(t) / seconds_per_day), &m, &d);
    return d;
}

so_int time_time_hour(time_time t) {
    return (so_int)(abs_sec(t) % seconds_per_day) / seconds_per_hour;
}

so_int time_time_minute(time_time t) {
    return (so_int)(abs_sec(t) % seconds_per_hour) / seconds_per_minute;
}

so_int time_time_second(time_time t) {
    return (so_int)(abs_sec(t) % seconds_per_minute);
}

so_int time_time_nanosecond(time_time t) {
    return get_nsec(t);
}

time_weekday time_time_weekday(time_time t) {
    return days_weekday(abs_sec(t) / seconds_per_day);
}

so_int time_time_year_day(time_time t) {
    return split_yday(split_days(abs_sec(t) / seconds_per_day));
}

so_int time_time_iso_week(time_time t, so_int* week) {
    // The first week of a year is the one with the first Thursday of the
    // year, and weeks start on Monday. So move to the Thursday of t's week:
    // Monday +3, Tuesday +2, ... Sunday -3.
    uint64_t days = abs_sec(t) / seconds_per_day;
    so_int wday = (so_int)days_weekday(days - 1) + 1;  // Monday = 1, ..., Sunday = 7
    uint64_t thu = days + (uint64_t)(int64_t)(time_thursday - wday);
    abs_split s = split_days(thu);
    if (week) *week = (split_yday(s) - 1) / 7 + 1;
    return (so_int)split_year(s);
}

// --- Comparison ---

bool time_time_is_zero(time_time t) {
    // A time with a monotonic reading is after 1885, so it is not zero.
    // Otherwise, wall holds the nanoseconds alone and ext the seconds.
    return t.wall == 0 && t.ext == 0;
}

so_int time_time_compare(time_time t, time_time u) {
    int64_t tc, uc;
    if (t.wall & u.wall & has_mono) {
        tc = t.ext;
        uc = u.ext;
    } else {
        tc = get_sec(t);
        uc = get_sec(u);
        if (tc == uc) {
            tc = get_nsec(t);
            uc = get_nsec(u);
        }
    }
    return (tc > uc) - (tc < uc);
}

bool time_time_before(time_time t, time_time u) {
    return time_time_compare(t, u) < 0;
}

bool time_time_after(time_time t, time_time u) {
    return time_time_compare(t, u) > 0;
}

bool time_time_equal(time_time t, time_time u) {
    return time_time_compare(t, u) == 0;
}

// --- Arithmetic ---

time_time time_time_add(time_time t, time_duration d) {
    int64_t dsec = d / 1000000000;
    int32_t ns = get_nsec(t) + (int32_t)(d % 1000000000);
    if (ns >= 1000000000) {
        dsec++;
        ns -= 1000000000;
    } else if (ns < 0) {
        dsec--;
        ns += 1000000000;
    }
    t.wall = (t.wall & ~nsec_mask) | (uint64_t)ns;
    t = add_sec(t, dsec);
    if (t.wall & has_mono) {
        int64_t te = (int64_t)((uint64_t)t.ext + (uint64_t)d);
        if ((d < 0 && te > t.ext) || (d > 0 && te < t.ext)) {
            // The monotonic reading is out of range; degrade to wall-only.
            t = strip_mono(t);
        } else {
            t.ext = te;
        }
    }
    return t;
}

static time_duration sub_mono(int64_t t, int64_t u) {
    time_duration d = (time_duration)((uint64_t)t - (uint64_t)u);
    if (d < 0 && t > u) return max_duration;  // t - u is positive out of range
    if (d > 0 && t < u) return min_duration;  // t - u is negative out of range
    return d;
}

time_duration time_time_sub(time_time t, time_time u) {
    if (t.wall & u.wall & has_mono) {
        return sub_mono(t.ext, u.ext);
    }
    uint64_t s = (uint64_t)get_sec(t) - (uint64_t)get_sec(u);
    uint64_t ns = (uint64_t)(int64_t)(get_nsec(t) - get_nsec(u));
    time_duration d = (time_duration)(s * (uint64_t)time_second + ns);
    // Check for overflow or underflow.
    if (time_time_equal(time_time_add(u, d), t)) return d;
    return time_time_before(t, u) ? min_duration : max_duration;
}

time_duration time_since(time_time t) {
    if (t.wall & has_mono) {
        // Sub would use the monotonic readings alone.
        return sub_mono(so_time_mono(), t.ext);
    }
    return time_time_sub(time_now(), t);
}

time_duration time_until(time_time t) {
    if (t.wall & has_mono) {
        return sub_mono(t.ext, so_time_mono());
    }
    return time_time_sub(t, time_now());
}

time_time time_time_add_date(time_time t, so_int years, so_int months, so_int days) {
    int64_t year;
    so_int month, day, hour, min, s;
    time__civil(t, &year, &month, &day, &hour, &min, &s);
    // Like Go's int arithmetic, the sums wrap around on overflow.
    int64_t y = (int64_t)((uint64_t)year + (uint64_t)(int64_t)years);
    int64_t m = (int64_t)((uint64_t)(int64_t)month + (uint64_t)(int64_t)months);
    int64_t d = (int64_t)((uint64_t)(int64_t)day + (uint64_t)(int64_t)days);
    return time__from_civil(y, m, d, hour, min, s, get_nsec(t), t.off);
}

// div returns the remainder of t divided by d, for d > 0.
static time_duration time_div(time_time t, time_duration d) {
    bool neg = false;
    int32_t ns = get_nsec(t);
    int64_t s = get_sec(t);
    if (s < 0) {
        // Operate on the absolute value.
        neg = true;
        s = (int64_t)(0 - (uint64_t)s);
        ns = -ns;
        if (ns < 0) {
            ns += 1000000000;
            s--;  // s >= 1 before the decrement, so it is safe
        }
    }

    time_duration r;
    if (d < time_second && time_second % (d + d) == 0) {
        // Special case: 2d divides 1 second.
        r = ns % (int32_t)d;
    } else if (d % time_second == 0) {
        // Special case: d is a multiple of 1 second.
        int64_t d1 = d / time_second;
        r = s % d1 * time_second + ns;
    } else {
        // General case: compute the nanoseconds as a 128-bit number (u1, u0),
        // then the remainder by subtracting d<<k for decreasing k.
        uint64_t us = (uint64_t)s;
        uint64_t tmp = (us >> 32) * 1000000000;
        uint64_t u1 = tmp >> 32;
        uint64_t u0 = tmp << 32;
        tmp = (us & 0xFFFFFFFF) * 1000000000;
        uint64_t u0x = u0;
        u0 += tmp;
        if (u0 < u0x) u1++;
        u0x = u0;
        u0 += (uint64_t)ns;
        if (u0 < u0x) u1++;

        uint64_t d1 = (uint64_t)d;
        while ((d1 >> 63) != 1) d1 <<= 1;
        uint64_t d0 = 0;
        for (;;) {
            if (u1 > d1 || (u1 == d1 && u0 >= d0)) {
                u0x = u0;
                u0 -= d0;
                if (u0 > u0x) u1--;
                u1 -= d1;
            }
            if (d1 == 0 && d0 == (uint64_t)d) break;
            d0 >>= 1;
            d0 |= (d1 & 1) << 63;
            d1 >>= 1;
        }
        r = (time_duration)u0;
    }

    if (neg && r != 0) r = d - r;
    return r;
}

time_time time_time_truncate(time_time t, time_duration d) {
    t = strip_mono(t);
    if (d <= 0) return t;
    return time_time_add(t, -time_div(t, d));
}

// less_than_half reports whether x+x < y without overflow, for x, y >= 0.
static bool less_than_half(time_duration x, time_duration y) {
    return (uint64_t)x + (uint64_t)x < (uint64_t)y;
}

time_time time_time_round(time_time t, time_duration d) {
    t = strip_mono(t);
    if (d <= 0) return t;
    time_duration r = time_div(t, d);
    if (less_than_half(r, d)) return time_time_add(t, -r);
    return time_time_add(t, d - r);
}

// --- Unix time ---

int64_t time_time_unix(time_time t) {
    return unix_sec(t);
}

int64_t time_time_unix_milli(time_time t) {
    return (int64_t)((uint64_t)unix_sec(t) * 1000 + (uint64_t)(get_nsec(t) / 1000000));
}

int64_t time_time_unix_micro(time_time t) {
    return (int64_t)((uint64_t)unix_sec(t) * 1000000 + (uint64_t)(get_nsec(t) / 1000));
}

int64_t time_time_unix_nano(time_time t) {
    return (int64_t)((uint64_t)unix_sec(t) * 1000000000 + (uint64_t)get_nsec(t));
}

// --- Sleep ---

void time_sleep(time_duration d) {
    if (d <= 0) return;
    so_time_sleep(d);
}

// --- Names ---

static const so_string month_names[] = {
    so_str("January"),
    so_str("February"),
    so_str("March"),
    so_str("April"),
    so_str("May"),
    so_str("June"),
    so_str("July"),
    so_str("August"),
    so_str("September"),
    so_str("October"),
    so_str("November"),
    so_str("December"),
};

so_string time_month_string(time_month m) {
    if (m < time_january || m > time_december) return so_str("?");
    return month_names[m - 1];
}

static const so_string weekday_names[] = {
    so_str("Sunday"),
    so_str("Monday"),
    so_str("Tuesday"),
    so_str("Wednesday"),
    so_str("Thursday"),
    so_str("Friday"),
    so_str("Saturday"),
};

so_string time_weekday_string(time_weekday d) {
    if (d < time_sunday || d > time_saturday) return so_str("?");
    return weekday_names[d];
}
