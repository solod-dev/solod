#include "so/testing/testing.h"
#include "so/time/time.h"

// Test vectors come from Go's time (see gen/time).

typedef struct {
    int64_t sec, nsec;
    time_offset off;
    so_int year, month, day, hour, min, sec_, weekday, yday, iso_year, iso_week;
} civil_case;
static const civil_case civil_cases[] = {
#include "so/time/testdata/civil.inc"
};

// The fields are int64_t, wider than so_int on 32-bit platforms: rows that
// don't fit are skipped there.
typedef struct {
    int64_t year, month, day, hour, min, sec, nsec;
    time_offset off;
    int64_t unix_sec, unix_nsec;
} date_case;
static const date_case date_cases[] = {
#include "so/time/testdata/date.inc"
};

typedef struct {
    int64_t sec, nsec;
    time_offset off;
    so_string layout, want;
} format_case;
static const format_case format_cases[] = {
#include "so/time/testdata/format.inc"
};

typedef struct {
    so_string layout, value;
    so_error* err;
    int64_t sec, nsec;
    time_offset want_off;
} parse_case;
static const parse_case parse_cases[] = {
#include "so/time/testdata/parse.inc"
};

typedef struct {
    time_duration d;
    so_string s;
} duration_case;
static const duration_case duration_cases[] = {
#include "so/time/testdata/duration.inc"
};

typedef struct {
    so_string s;
    time_duration d;
    so_error* err;
} parse_duration_case;
static const parse_duration_case parse_duration_cases[] = {
#include "so/time/testdata/parse_duration.inc"
};

typedef struct {
    time_duration d, m, truncate, round;
} duration_round_case;
static const duration_round_case duration_round_cases[] = {
#include "so/time/testdata/duration_round.inc"
};

typedef struct {
    int64_t sec, nsec;
    time_duration d;
    int64_t trunc_sec, trunc_nsec, round_sec, round_nsec;
} round_case;
static const round_case round_cases[] = {
#include "so/time/testdata/round.inc"
};

typedef struct {
    int64_t sec, nsec;
    time_offset off;
    int64_t years, months, days;
    int64_t want_sec, want_nsec;
} add_date_case;
static const add_date_case add_date_cases[] = {
#include "so/time/testdata/add_date.inc"
};

typedef struct {
    int64_t sec, nsec;
    time_duration d;
    int64_t want_sec, want_nsec;
    time_duration sub;
} add_case;
static const add_case add_cases[] = {
#include "so/time/testdata/add.inc"
};

// want_unix reports whether t is the Unix time sec + nsec.
static bool want_unix(testing_t* t, time_time tm, int64_t sec, int64_t nsec) {
    return testing_want_equal(t, time_time_unix(tm), sec) &&
           testing_want_equal(t, time_time_nanosecond(tm), nsec);
}

// fits reports whether x fits in so_int.
static bool fits(int64_t x) {
    return (so_int)x == x;
}

// --- Durations ---

static void test_duration_string(testing_t* t) {
    so_byte buf[time_max_duration_len];
    so_bytes b = so_make_slice(so_bytes, buf);
    for (so_int i = 0; i < so_countof(duration_cases); i++) {
        testing_row(t, i);
        testing_want_equal(t, time_duration_string(duration_cases[i].d, b), duration_cases[i].s);
    }
    testing_want_equal(t, time_duration_string(INT64_MIN, b).len, time_max_duration_len);
    so_byte small[time_max_duration_len - 1];
    testing_want_panic(t, time_duration_string(INT64_MIN, so_make_slice(so_bytes, small)));
}

static void test_parse_duration(testing_t* t) {
    for (so_int i = 0; i < so_countof(parse_duration_cases); i++) {
        testing_row(t, i);
        const parse_duration_case* c = &parse_duration_cases[i];
        time_duration d = -42;
        testing_want_equal(t, time_parse_duration(c->s, &d), c->err);
        testing_want_equal(t, d, c->d);
    }
}

static void test_duration_round(testing_t* t) {
    for (so_int i = 0; i < so_countof(duration_round_cases); i++) {
        testing_row(t, i);
        const duration_round_case* c = &duration_round_cases[i];
        testing_want_equal(t, time_duration_truncate(c->d, c->m), c->truncate);
        testing_want_equal(t, time_duration_round(c->d, c->m), c->round);
    }
}

static void test_duration_units(testing_t* t) {
    time_duration d = 90 * time_minute;
    testing_want_true(t, time_duration_hours(d) == 1.5);
    testing_want_true(t, time_duration_minutes(d) == 90);
    testing_want_true(t, time_duration_seconds(d) == 5400);
    testing_want_true(t, time_duration_seconds(1500 * time_millisecond) == 1.5);
    testing_want_true(t, time_duration_seconds(-time_nanosecond) == -1e-9);
    testing_want_equal(t, time_duration_abs(-time_second), time_second);
    testing_want_equal(t, time_duration_abs(time_second), time_second);
    testing_want_equal(t, time_duration_abs(INT64_MIN), INT64_MAX);
}

// --- Months and weekdays ---

static void test_names(testing_t* t) {
    testing_want_equal(t, time_month_string(time_january), so_str("January"));
    testing_want_equal(t, time_month_string(time_december), so_str("December"));
    testing_want_equal(t, time_month_string(0), so_str("?"));
    testing_want_equal(t, time_month_string(13), so_str("?"));
    testing_want_equal(t, time_weekday_string(time_sunday), so_str("Sunday"));
    testing_want_equal(t, time_weekday_string(time_saturday), so_str("Saturday"));
    testing_want_equal(t, time_weekday_string(-1), so_str("?"));
    testing_want_equal(t, time_weekday_string(7), so_str("?"));
}

// --- Calendar ---

static void test_civil(testing_t* t) {
    for (so_int i = 0; i < so_countof(civil_cases); i++) {
        testing_row(t, i);
        const civil_case* c = &civil_cases[i];
        time_time tm = time_time_in(time_unix(c->sec, c->nsec), c->off);
        so_int year, day, hour, min, sec;
        time_month month;
        time_time_date(tm, &year, &month, &day);
        time_time_clock(tm, &hour, &min, &sec);
        testing_want_equal(t, year, c->year);
        testing_want_equal(t, month, c->month);
        testing_want_equal(t, day, c->day);
        testing_want_equal(t, hour, c->hour);
        testing_want_equal(t, min, c->min);
        testing_want_equal(t, sec, c->sec_);
        testing_want_equal(t, time_time_year(tm), c->year);
        testing_want_equal(t, time_time_month(tm), c->month);
        testing_want_equal(t, time_time_day(tm), c->day);
        testing_want_equal(t, time_time_hour(tm), c->hour);
        testing_want_equal(t, time_time_minute(tm), c->min);
        testing_want_equal(t, time_time_second(tm), c->sec_);
        testing_want_equal(t, time_time_nanosecond(tm), c->nsec);
        testing_want_equal(t, time_time_weekday(tm), c->weekday);
        testing_want_equal(t, time_time_year_day(tm), c->yday);
        so_int week = 0;
        testing_want_equal(t, time_time_iso_week(tm, &week), c->iso_year);
        testing_want_equal(t, week, c->iso_week);
        testing_want_equal(t, time_time_offset(tm), c->off);
        testing_want_equal(t, time_time_unix(tm), c->sec);
    }
    // The out-params may be NULL.
    time_time_date(time_unix(0, 0), NULL, NULL, NULL);
    time_time_clock(time_unix(0, 0), NULL, NULL, NULL);
    testing_want_equal(t, time_time_iso_week(time_unix(0, 0), NULL), 1970);
}

static void test_date(testing_t* t) {
    for (so_int i = 0; i < so_countof(date_cases); i++) {
        testing_row(t, i);
        const date_case* c = &date_cases[i];
        if (!fits(c->year) || !fits(c->month) || !fits(c->day) || !fits(c->hour) || !fits(c->min) ||
            !fits(c->sec) || !fits(c->nsec)) {
            continue;
        }
        // The fields fit in so_int (checked above).
        time_time tm = time_date((so_int)c->year, (time_month)c->month, (so_int)c->day, (so_int)c->hour,
                                 (so_int)c->min, (so_int)c->sec, (so_int)c->nsec, c->off);
        want_unix(t, tm, c->unix_sec, c->unix_nsec);
        testing_want_equal(t, time_time_offset(tm), c->off);
    }
}

static void test_zero(testing_t* t) {
    time_time zero = {0};
    testing_want_true(t, time_time_is_zero(zero));
    testing_want_equal(t, time_time_unix(zero), INT64_C(-62135596800));
    testing_want_equal(t, time_time_year(zero), 1);
    testing_want_equal(t, time_time_month(zero), time_january);
    testing_want_equal(t, time_time_day(zero), 1);
    testing_want_true(t, time_time_is_zero(time_date(1, 1, 1, 0, 0, 0, 0, time_utc)));
    testing_want_true(t, !time_time_is_zero(time_unix(0, 0)));
    // The same instant at another offset is not the zero time's fields,
    // but it is still the zero instant.
    testing_want_true(t, time_time_is_zero(time_time_in(zero, 3600)));
}

static void test_unix(testing_t* t) {
    time_time tm = time_unix(1136239445, 123456789);
    testing_want_equal(t, time_time_unix(tm), 1136239445);
    testing_want_equal(t, time_time_unix_milli(tm), INT64_C(1136239445123));
    testing_want_equal(t, time_time_unix_micro(tm), INT64_C(1136239445123456));
    testing_want_equal(t, time_time_unix_nano(tm), INT64_C(1136239445123456789));
    testing_want_true(t, time_time_equal(time_unix_milli(INT64_C(1136239445123)), time_unix(1136239445, 123000000)));
    testing_want_true(t, time_time_equal(time_unix_micro(-1), time_unix(-1, 999999000)));
    testing_want_true(t, time_time_equal(time_unix_milli(-1001), time_unix(-2, 999000000)));
    // nsec outside [0, 1e9) is normalized.
    testing_want_true(t, time_time_equal(time_unix(1, -1), time_unix(0, 999999999)));
    testing_want_true(t, time_time_equal(time_unix(0, 3000000001), time_unix(3, 1)));
}

// --- Comparison ---

static void test_compare(testing_t* t) {
    time_time a = time_unix(100, 5);
    time_time b = time_unix(100, 6);
    testing_want_true(t, time_time_before(a, b));
    testing_want_true(t, !time_time_before(b, a));
    testing_want_true(t, time_time_after(b, a));
    testing_want_true(t, !time_time_after(a, a));
    testing_want_equal(t, time_time_compare(a, b), -1);
    testing_want_equal(t, time_time_compare(b, a), 1);
    testing_want_equal(t, time_time_compare(a, a), 0);
    // Equal compares instants, not offsets.
    time_time c = time_time_in(a, -34200);
    testing_want_true(t, time_time_equal(a, c));
    testing_want_equal(t, time_time_compare(a, c), 0);
    testing_want_true(t, time_time_before(time_unix(-1, 0), time_unix(0, 0)));
}

// --- Arithmetic ---

static void test_add(testing_t* t) {
    for (so_int i = 0; i < so_countof(add_cases); i++) {
        testing_row(t, i);
        const add_case* c = &add_cases[i];
        time_time a = time_unix(c->sec, c->nsec);
        time_time b = time_time_add(a, c->d);
        want_unix(t, b, c->want_sec, c->want_nsec);
        testing_want_equal(t, time_time_sub(b, a), c->sub);
    }
}

static void test_add_date(testing_t* t) {
    for (so_int i = 0; i < so_countof(add_date_cases); i++) {
        testing_row(t, i);
        const add_date_case* c = &add_date_cases[i];
        if (!fits(c->years) || !fits(c->months) || !fits(c->days)) {
            continue;
        }
        time_time a = time_time_in(time_unix(c->sec, c->nsec), c->off);
        time_time b = time_time_add_date(a, (so_int)c->years, (so_int)c->months, (so_int)c->days);
        want_unix(t, b, c->want_sec, c->want_nsec);
        testing_want_equal(t, time_time_offset(b), c->off);
    }
}

static void test_round(testing_t* t) {
    for (so_int i = 0; i < so_countof(round_cases); i++) {
        testing_row(t, i);
        const round_case* c = &round_cases[i];
        time_time a = time_unix(c->sec, c->nsec);
        want_unix(t, time_time_truncate(a, c->d), c->trunc_sec, c->trunc_nsec);
        want_unix(t, time_time_round(a, c->d), c->round_sec, c->round_nsec);
    }
    // Rounding works on the absolute time, not at the offset.
    time_time a = time_time_in(time_unix(5400, 0), 1800);
    testing_want_equal(t, time_time_unix(time_time_truncate(a, time_hour)), 3600);
    testing_want_equal(t, time_time_offset(time_time_truncate(a, time_hour)), 1800);
}

// --- Formatting and parsing ---

static void test_format(testing_t* t) {
    so_byte buf[time_max_format_len];
    so_bytes b = so_make_slice(so_bytes, buf);
    for (so_int i = 0; i < so_countof(format_cases); i++) {
        testing_row(t, i);
        const format_case* c = &format_cases[i];
        time_time tm = time_time_in(time_unix(c->sec, c->nsec), c->off);
        testing_want_equal(t, time_time_format(tm, b, c->layout), c->want);
    }
}

static void test_format_panics(testing_t* t) {
    so_byte buf[time_max_format_len];
    so_bytes b = so_make_slice(so_bytes, buf);
    time_time tm = time_unix(0, 0);
    testing_want_panic(t, time_time_format(tm, b, so_str("Jan 2 2006")));
    testing_want_panic(t, time_time_format(tm, b, so_str("")));
    so_byte small[20];  // len("1970-01-01T00:00:00Z")
    so_bytes sb = so_make_slice(so_bytes, small);
    testing_want_equal(t, time_time_format(tm, sb, time_rfc3339), so_str("1970-01-01T00:00:00Z"));
    testing_want_panic(t, time_time_format(time_unix(0, 1), sb, time_rfc3339_nano));
    time_time out;
    testing_want_panic(t, time_parse(so_str("Jan 2 2006"), so_str("x"), &out));
}

static void test_parse(testing_t* t) {
    for (so_int i = 0; i < so_countof(parse_cases); i++) {
        testing_row(t, i);
        const parse_case* c = &parse_cases[i];
        time_time tm = time_unix(42, 42);
        testing_want_equal(t, time_parse(c->layout, c->value, &tm), c->err);
        if (c->err) {
            testing_want_true(t, time_time_is_zero(tm));
            continue;
        }
        want_unix(t, tm, c->sec, c->nsec);
        testing_want_equal(t, time_time_offset(tm), c->want_off);
    }
}

static void test_format_parse(testing_t* t) {
    // Formatting and parsing round-trip with the RFC 3339 layouts.
    so_byte buf[time_max_format_len];
    so_bytes b = so_make_slice(so_bytes, buf);
    for (so_int i = 0; i < so_countof(format_cases); i++) {
        const format_case* c = &format_cases[i];
        if (!so_string_eq(c->layout, time_rfc3339_nano) || c->off % 60 != 0 || c->off > 86400 ||
            c->off < -86400) {
            continue;  // the parser takes offsets in whole minutes up to 24h
        }
        time_time tm = time_time_in(time_unix(c->sec, c->nsec), c->off);
        if (c->sec < -62198755200 || c->sec > 253433836800 || time_time_year(tm) < 0 ||
            time_time_year(tm) > 9999) {
            continue;  // and 4-digit years
        }
        testing_row(t, i);
        so_string s = time_time_format(tm, b, time_rfc3339_nano);
        time_time got;
        if (!testing_want_equal(t, time_parse(time_rfc3339_nano, s, &got), NULL)) {
            continue;
        }
        testing_want_true(t, time_time_equal(got, tm));
        testing_want_equal(t, time_time_offset(got), c->off);
    }
}

// --- Clock ---

static void test_now(testing_t* t) {
    time_time a = time_now();
    testing_want_true(t, time_time_year(a) >= 2024);
    testing_want_equal(t, time_time_offset(a), time_utc);
    time_time b = time_now();
    testing_want_true(t, !time_time_before(b, a));
    testing_want_true(t, time_time_sub(b, a) >= 0);
    testing_want_true(t, time_since(a) >= 0);
    testing_want_true(t, time_until(a) <= 0);
    // A time without a monotonic reading still works.
    time_time c = time_time_in(a, time_utc);
    testing_want_true(t, time_time_equal(a, c));
}

static void test_sleep(testing_t* t) {
    time_sleep(0);
    time_sleep(-time_second);
    time_time a = time_now();
    time_sleep(2 * time_millisecond);
    testing_want_true(t, time_since(a) >= 2 * time_millisecond);
}

static void test_sub_saturates(testing_t* t) {
    time_time lo = time_unix(INT64_MIN / 2, 0);
    time_time hi = time_unix(INT64_MAX / 2, 0);
    testing_want_equal(t, time_time_sub(hi, lo), INT64_MAX);
    testing_want_equal(t, time_time_sub(lo, hi), INT64_MIN);
}

static const testing_test tests[] = {
    {"duration_string", test_duration_string},
    {"parse_duration", test_parse_duration},
    {"duration_round", test_duration_round},
    {"duration_units", test_duration_units},
    {"names", test_names},
    {"civil", test_civil},
    {"date", test_date},
    {"zero", test_zero},
    {"unix", test_unix},
    {"compare", test_compare},
    {"add", test_add},
    {"add_date", test_add_date},
    {"round", test_round},
    {"format", test_format},
    {"format_panics", test_format_panics},
    {"parse", test_parse},
    {"format_parse", test_format_parse},
    {"now", test_now},
    {"sleep", test_sleep},
    {"sub_saturates", test_sub_saturates},
};

const testing_suite time_tests = {"time", tests, so_countof(tests)};
