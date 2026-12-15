// Package time provides functionality for measuring and displaying time.
// Ported from Go's time, with fewer features:
//
//   - Fixed UTC offsets instead of locations (no time zone database).
//   - Formatting and parsing support only a few common layouts (RFC 3339
//     and friends), not arbitrary ones.
//   - No timers or tickers.
//
// The calendrical calculations always assume a Gregorian calendar, with no
// leap seconds. Nothing in this package allocates memory.
//
// # Monotonic clocks
//
// Operating systems provide both a "wall clock", which is subject to changes
// for clock synchronization, and a "monotonic clock", which is not. The wall
// clock is for telling time and the monotonic clock is for measuring time.
// The time returned by time_now contains both readings: time-telling
// operations use the wall clock reading, and time-measuring operations
// (comparisons and subtractions) use the monotonic one. So this always
// computes a positive elapsed time, even if the wall clock changes meanwhile:
//
//	time_time start = time_now();
//	// ... operation that takes 20 milliseconds ...
//	time_duration elapsed = time_since(start);
//
// If both times have a monotonic reading, time_time_before, _after, _equal,
// _compare and _sub use the monotonic readings alone. Otherwise they use the
// wall clock readings. time_time_add adds the duration to both readings.
// time_time_add_date, _round, _truncate and _in are wall time computations,
// so their results have no monotonic reading. time_time_round(t, 0) is the
// canonical way to strip it.
//
// The monotonic reading has no meaning outside the current process, so
// time_date, time_parse and time_unix create times without one.
#pragma once

#include "so/builtin/builtin.h"

// --- Durations ---

// time_duration is the elapsed time between two instants as a nanosecond
// count. The representation limits the largest representable duration to
// approximately 290 years.
typedef int64_t time_duration;

// Common durations. There is no definition for units of day or larger, to
// avoid confusion across daylight saving time transitions.
//
// To count the number of units in a duration, divide:
//
//	int64_t ms = d / time_millisecond;
//
// To convert an integer number of units to a duration, multiply:
//
//	time_duration d = 10 * time_second;
#define time_nanosecond ((time_duration)1)
#define time_microsecond (1000 * time_nanosecond)
#define time_millisecond (1000 * time_microsecond)
#define time_second (1000 * time_millisecond)
#define time_minute (60 * time_second)
#define time_hour (60 * time_minute)

enum {
    // The maximum length of a formatted duration: "-2562047h47m16.854775808s".
    time_max_duration_len = 25,
};

// time_duration_string formats d into dst in the form "72h3m0.5s" and
// returns a view of it. Leading zero units are omitted. Durations less than
// one second use a smaller unit (ms, µs or ns) so that the leading digit is
// non-zero. The zero duration formats as "0s". It panics if dst lacks
// capacity for the result (time_max_duration_len is always enough).
so_string time_duration_string(time_duration d, so_bytes dst);

// time_parse_duration parses a duration string: a possibly signed sequence
// of decimal numbers, each with an optional fraction and a unit suffix, such
// as "300ms", "-1.5h" or "2h45m". Valid units are "ns", "us" (or "µs"),
// "ms", "s", "m" and "h". It returns time_err_parse for invalid input or a
// duration out of range (and stores 0).
so_error* time_parse_duration(so_string s, time_duration* out);

// time_duration_seconds returns the duration as a floating-point number of
// seconds.
double time_duration_seconds(time_duration d);

// time_duration_minutes returns the duration as a floating-point number of
// minutes.
double time_duration_minutes(time_duration d);

// time_duration_hours returns the duration as a floating-point number of
// hours.
double time_duration_hours(time_duration d);

// time_duration_truncate returns the result of rounding d toward zero to a
// multiple of m. If m <= 0, it returns d unchanged.
time_duration time_duration_truncate(time_duration d, time_duration m);

// time_duration_round returns the result of rounding d to the nearest
// multiple of m, rounding halfway values away from zero. If the result
// overflows, it returns the maximum (or minimum) duration. If m <= 0, it
// returns d unchanged.
time_duration time_duration_round(time_duration d, time_duration m);

// time_duration_abs returns the absolute value of d. As a special case, the
// minimum duration is converted to the maximum duration.
time_duration time_duration_abs(time_duration d);

// --- Months and weekdays ---

// time_month is a month of the year (time_january = 1, ...).
typedef so_int time_month;

enum {
    time_january = 1,
    time_february,
    time_march,
    time_april,
    time_may,
    time_june,
    time_july,
    time_august,
    time_september,
    time_october,
    time_november,
    time_december,
};

// time_month_string returns the English name of the month ("January").
// It returns "?" for an invalid month.
so_string time_month_string(time_month m);

// time_weekday is a day of the week (time_sunday = 0, ...).
typedef so_int time_weekday;

enum {
    time_sunday = 0,
    time_monday,
    time_tuesday,
    time_wednesday,
    time_thursday,
    time_friday,
    time_saturday,
};

// time_weekday_string returns the English name of the day ("Sunday").
// It returns "?" for an invalid weekday.
so_string time_weekday_string(time_weekday d);

// --- Offsets ---

// time_offset is a fixed offset from UTC in seconds east of UTC.
// For example, UTC+03:00 is 3 * 60 * 60.
typedef int32_t time_offset;

enum {
    time_utc = 0,
};

// --- Times ---

// time_time is an instant in time with nanosecond precision, plus the UTC
// offset used to present it. Its fields are private. Pass and store times
// as values, not pointers.
//
// The zero value is January 1, year 1, 00:00:00.000000000 UTC. As this time
// is unlikely to come up in practice, time_time_is_zero gives a simple way
// of detecting a time that has not been initialized explicitly.
//
// Use time_time_equal to compare times, not memcmp: it ignores the offset
// and the monotonic reading.
typedef struct time_time {
    // wall and ext encode the wall time seconds, wall time nanoseconds, and
    // an optional monotonic clock reading, exactly as in Go's time.Time.
    uint64_t wall;
    int64_t ext;
    time_offset off;
} time_time;

// time_now returns the current time in UTC, with a monotonic reading.
//
time_time time_now(void);

// time_date returns the time corresponding to
//
//	yyyy-mm-dd hh:mm:ss + nsec nanoseconds
//
// at the given offset. The month, day, hour, min, sec and nsec values may
// be outside their usual ranges and are normalized during the conversion.
// For example, October 32 converts to November 1.
time_time time_date(so_int year, time_month month, so_int day, so_int hour, so_int min, so_int sec, so_int nsec,
                    time_offset off);

// time_unix returns the UTC time corresponding to the given Unix time, sec
// seconds and nsec nanoseconds since January 1, 1970 UTC. It is valid to
// pass nsec outside the range [0, 999999999].
time_time time_unix(int64_t sec, int64_t nsec);

// time_unix_milli returns the UTC time corresponding to the given Unix time,
// msec milliseconds since January 1, 1970 UTC.
time_time time_unix_milli(int64_t msec);

// time_unix_micro returns the UTC time corresponding to the given Unix time,
// usec microseconds since January 1, 1970 UTC.
time_time time_unix_micro(int64_t usec);

// time_since returns the time elapsed since t. It is shorthand for
// time_time_sub(time_now(), t).
time_duration time_since(time_time t);

// time_until returns the duration until t. It is shorthand for
// time_time_sub(t, time_now()).
time_duration time_until(time_time t);

// time_sleep pauses the current thread for at least the duration d. A
// negative or zero duration returns immediately.
void time_sleep(time_duration d);

// --- Offset ---

// time_time_offset returns the UTC offset of t.
time_offset time_time_offset(time_time t);

// time_time_in returns the same instant as t, presented at the given offset.
// The result has no monotonic reading.
time_time time_time_in(time_time t, time_offset off);

// --- Calendar ---

// The calendar functions present t at its own offset. On 32-bit platforms,
// a year outside the range of so_int (billions of years away) is truncated.

// time_time_date stores the year, month and day of t in the given pointers
// (each may be NULL).
void time_time_date(time_time t, so_int* year, time_month* month, so_int* day);

// time_time_clock stores the hour, minute and second of t in the given
// pointers (each may be NULL).
void time_time_clock(time_time t, so_int* hour, so_int* min, so_int* sec);

// time_time_year returns the year of t.
so_int time_time_year(time_time t);

// time_time_month returns the month of the year of t.
time_month time_time_month(time_time t);

// time_time_day returns the day of the month of t.
so_int time_time_day(time_time t);

// time_time_hour returns the hour of t, in the range [0, 23].
so_int time_time_hour(time_time t);

// time_time_minute returns the minute of the hour of t, in the range [0, 59].
so_int time_time_minute(time_time t);

// time_time_second returns the second of the minute of t, in the range
// [0, 59].
so_int time_time_second(time_time t);

// time_time_nanosecond returns the nanosecond of the second of t, in the
// range [0, 999999999].
so_int time_time_nanosecond(time_time t);

// time_time_weekday returns the day of the week of t.
time_weekday time_time_weekday(time_time t);

// time_time_year_day returns the day of the year of t, in the range [1, 365]
// for non-leap years, and [1, 366] in leap years.
so_int time_time_year_day(time_time t);

// time_time_iso_week returns the ISO 8601 year of t and stores the week
// number (in the range [1, 53]) in week (if not NULL). Jan 01 to Jan 03 of
// year n might belong to week 52 or 53 of year n-1, and Dec 29 to Dec 31
// might belong to week 1 of year n+1.
so_int time_time_iso_week(time_time t, so_int* week);

// --- Comparison ---

// time_time_is_zero reports whether t is the zero time instant,
// January 1, year 1, 00:00:00 UTC.
bool time_time_is_zero(time_time t);

// time_time_before reports whether the instant t is before u.
bool time_time_before(time_time t, time_time u);

// time_time_after reports whether the instant t is after u.
bool time_time_after(time_time t, time_time u);

// time_time_equal reports whether t and u are the same instant. Times at
// different offsets can be equal. For example, 6:00 +0200 and 4:00 UTC are
// equal.
bool time_time_equal(time_time t, time_time u);

// time_time_compare compares the instant t with u. It returns -1 if t is
// before u, +1 if t is after u, and 0 if they are the same.
so_int time_time_compare(time_time t, time_time u);

// --- Arithmetic ---

// time_time_add returns the time t+d.
time_time time_time_add(time_time t, time_duration d);

// time_time_sub returns the duration t-u. If the result exceeds the maximum
// (or minimum) value that can be stored in a duration, it returns the
// maximum (or minimum) duration. To compute t-d for a duration d, use
// time_time_add(t, -d).
time_duration time_time_sub(time_time t, time_time u);

// time_time_add_date returns the time corresponding to adding the given
// number of years, months and days to t. For example, adding (-1, 2, 3) to
// January 1, 2011 returns March 4, 2010. It normalizes its result in the
// same way as time_date, so adding one month to October 31 yields
// December 1, the normalized form of November 31.
time_time time_time_add_date(time_time t, so_int years, so_int months, so_int days);

// time_time_truncate returns the result of rounding t down to a multiple of
// d (since the zero time). If d <= 0, it returns t stripped of any monotonic
// reading but otherwise unchanged.
//
// It operates on the time as an absolute duration since the zero time, not
// on the presentation form, so truncating to time_hour can return a time
// with a non-zero minute, depending on the offset.
time_time time_time_truncate(time_time t, time_duration d);

// time_time_round returns the result of rounding t to the nearest multiple
// of d (since the zero time), rounding halfway values up. If d <= 0, it
// returns t stripped of any monotonic reading but otherwise unchanged.
// Works on the absolute time, like time_time_truncate.
time_time time_time_round(time_time t, time_duration d);

// --- Unix time ---

// time_time_unix returns t as a Unix time, the number of seconds elapsed
// since January 1, 1970 UTC. The result does not depend on the offset.
int64_t time_time_unix(time_time t);

// time_time_unix_milli returns t as a Unix time in milliseconds. The result
// is undefined if it doesn't fit in an int64_t (a date more than 292 million
// years before or after 1970).
int64_t time_time_unix_milli(time_time t);

// time_time_unix_micro returns t as a Unix time in microseconds. The result
// is undefined if it doesn't fit in an int64_t (a date before year -290307
// or after year 294246).
int64_t time_time_unix_micro(time_time t);

// time_time_unix_nano returns t as a Unix time in nanoseconds. The result is
// undefined if it doesn't fit in an int64_t (a date before year 1678 or
// after 2262).
int64_t time_time_unix_nano(time_time t);

// --- Formatting and parsing ---

// Layouts for time_time_format and time_parse. Always pass one of these
// constants: the contents of a layout string are not part of the API and may
// change. Any other layout panics.
#define time_rfc3339 so_str("2006-01-02T15:04:05Z07:00")
#define time_rfc3339_nano so_str("2006-01-02T15:04:05.999999999Z07:00")
#define time_date_time so_str("2006-01-02 15:04:05")
#define time_date_only so_str("2006-01-02")
#define time_time_only so_str("15:04:05")

enum {
    // The maximum length of a time formatted in any of the layouts above,
    // for any year a time_time can hold.
    time_max_format_len = 48,
};

// time_err_parse is returned when a time or a duration cannot be parsed.
extern so_error time_err_parse;

// time_time_format formats t at its offset into dst according to layout and
// returns a view of it. It panics if the layout is not supported, or if dst
// lacks capacity for the result (time_max_format_len is always enough).
//
// time_rfc3339_nano drops trailing zeros from the fractional second, and the
// fraction itself if it is zero. The offset formats as "Z" for UTC.
so_string time_time_format(time_time t, so_bytes dst, so_string layout);

// time_parse parses value according to layout and stores the result in
// out. The result keeps the offset in value; a value without one (only
// RFC 3339 values have it) is taken to be in UTC.
//
// The input may contain a fractional second right after the seconds field,
// even if the layout does not show one. A time_time_only value is on
// January 1, year 0. It returns time_err_parse if value doesn't match layout
// or a field is out of range (and stores the zero time). It panics if the
// layout is not supported.
so_error* time_parse(so_string layout, so_string value, time_time* out);

// --- Clock hooks ---

// time_now, time_since, time_until and time_sleep reach the system through
// these functions. The hosted build defines them with the system clock. A
// freestanding target supplies its own definitions; the default (weak) ones
// panic, except so_time_mono, which returns 0.

// so_time_wall stores the current wall clock time as seconds and nanoseconds
// (in [0, 999999999]) since the Unix epoch.
void so_time_wall(int64_t* sec, int32_t* nsec);

// so_time_mono returns a monotonic count of nanoseconds from an arbitrary
// origin. The count must never decrease and must never be 0, because
// time_now reads 0 as the absence of a monotonic clock: then times hold a
// wall clock reading alone.
int64_t so_time_mono(void);

// so_time_sleep pauses for at least ns nanoseconds (ns > 0).
void so_time_sleep(int64_t ns);

// --- Internals shared between the package's files ---

// time__civil returns the date and clock of t at its offset, with a year
// that is exact for every time.
void time__civil(time_time t, int64_t* year, so_int* month, so_int* day, so_int* hour, so_int* min,
                 so_int* sec);

// time__from_civil is time_date with 64-bit fields.
time_time time__from_civil(int64_t year, int64_t month, int64_t day, int64_t hour, int64_t min,
                           int64_t sec, int64_t nsec, time_offset off);
