#include "so/testing/testing.h"
#include "so/time/time.h"

static void example_durations(testing_t* t) {
    // A duration is an int64_t count of nanoseconds.
    // To build a custom duration, use the unit constants.
    time_duration d = 1 * time_hour + 30 * time_minute;
    testing_want_true(t, time_duration_hours(d) == 1.5);

    // Format a duration into a buffer (no allocation).
    so_byte abuf[time_max_duration_len];
    so_bytes buf = so_make_slice(so_bytes, abuf);
    so_string s = time_duration_string(d, buf);
    testing_want_equal(t, s, so_str("1h30m0s"));

    // Parse a duration.
    so_error* err = time_parse_duration(so_str("1.5s"), &d);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, d, 1500 * time_millisecond);

    // Round a duration to a multiple of another.
    d = time_duration_round(1234567 * time_microsecond, time_second);
    testing_want_equal(t, d, 1 * time_second);
}

static void example_dates(testing_t* t) {
    // Build a time from calendar fields, at a UTC offset in seconds.
    // Here, 2006-01-02 15:04:05 at UTC-7.
    time_time tm = time_date(2006, time_january, 2, 15, 4, 5, 0, -7 * 3600);

    // Read the calendar fields back.
    so_int year, day;
    time_month month;
    time_time_date(tm, &year, &month, &day);
    testing_want_equal(t, year, 2006);
    testing_want_equal(t, month, time_january);
    testing_want_equal(t, day, 2);
    testing_want_equal(t, time_time_weekday(tm), time_monday);

    // The same instant at another offset (UTC) has other fields.
    time_time utc = time_time_in(tm, time_utc);
    testing_want_equal(t, time_time_hour(utc), 22);
    testing_want_true(t, time_time_equal(tm, utc));

    // Convert to and from Unix time.
    testing_want_equal(t, time_time_unix(tm), 1136239445);
    testing_want_true(t, time_time_equal(time_unix(1136239445, 0), tm));
}

static void example_arithmetic(testing_t* t) {
    // 2024-01-31 09:00
    time_time start = time_date(2024, time_january, 31, 9, 0, 0, 0, time_utc);

    // Add a duration.
    time_time end = time_time_add(start, 90 * time_minute);
    testing_want_equal(t, time_time_hour(end), 10);
    testing_want_equal(t, time_time_minute(end), 30);

    // Subtract two times to get a duration.
    testing_want_equal(t, time_time_sub(end, start), 90 * time_minute);
    testing_want_true(t, time_time_before(start, end));

    // Add calendar units. Out-of-range days carry over:
    // January 31 + 1 month is "February 31", which is March 2 in 2024.
    time_time next = time_time_add_date(start, 0, 1, 0);
    testing_want_equal(t, time_time_month(next), time_march);
    testing_want_equal(t, time_time_day(next), 2);

    // Truncate a time to the hour.
    time_time hour = time_time_truncate(end, time_hour);
    testing_want_equal(t, time_time_minute(hour), 0);
}

static void example_format(testing_t* t) {
    // Format a time into a buffer (no allocation).
    // Only the layout constants are supported.
    so_byte abuf[time_max_format_len];
    so_bytes buf = so_make_slice(so_bytes, abuf);
    time_time tm = time_date(2006, time_january, 2, 15, 4, 5, 0, 5 * 3600 + 30 * 60);
    testing_want_equal(t, time_time_format(tm, buf, time_rfc3339), so_str("2006-01-02T15:04:05+05:30"));
    testing_want_equal(t, time_time_format(tm, buf, time_date_only), so_str("2006-01-02"));

    // Parse a time. The result keeps the offset from the value.
    so_error* err = time_parse(time_rfc3339, so_str("2006-01-02T15:04:05+05:30"), &tm);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, time_time_offset(tm), 5 * 3600 + 30 * 60);
    testing_want_equal(t, time_time_unix(tm), 1136194445);

    // Values without an offset are in UTC.
    err = time_parse(time_date_time, so_str("2006-01-02 15:04:05"), &tm);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, time_time_offset(tm), time_utc);

    // Invalid input is an error.
    err = time_parse(time_date_only, so_str("2006-02-30"), &tm);
    testing_want_equal(t, err, &time_err_parse);
}

static void example_clock(testing_t* t) {
    // Measure elapsed time. time_now carries a monotonic clock reading,
    // so the measurement is immune to wall clock changes.
    time_time start = time_now();
    time_sleep(time_millisecond);
    time_duration elapsed = time_since(start);
    testing_want_true(t, elapsed >= time_millisecond);
}

static const testing_test tests[] = {
    {"durations", example_durations},
    {"dates", example_dates},
    {"arithmetic", example_arithmetic},
    {"format", example_format},
    {"clock", example_clock},
};

const testing_suite time_examples = {"time_examples", tests, so_countof(tests)};
