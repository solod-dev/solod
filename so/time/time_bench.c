#include "so/testing/benchmark.h"
#include "so/time/time.h"

static volatile int64_t sink_int;
static volatile so_string sink_str;

// --- Calendar ---

static void bench_date(testing_b* b) {
    time_time t = time_now();
    while (testing_b_loop(b)) {
        testing_keep(&t);  // keep the computation inside the loop
        so_int year, day;
        time_month month;
        time_time_date(t, &year, &month, &day);
        sink_int = year + month + day;
    }
}

static void bench_iso_week(testing_b* b) {
    time_time t = time_now();
    while (testing_b_loop(b)) {
        testing_keep(&t);
        so_int week;
        time_time_iso_week(t, &week);
        sink_int = week;
    }
}

// --- Formatting and parsing ---

static void format(testing_b* b, so_string layout) {
    so_byte buf[time_max_format_len];
    time_time t = time_unix(1265346057, 0);
    while (testing_b_loop(b)) {
        testing_keep(&t);
        sink_str = time_time_format(t, so_make_slice(so_bytes, buf), layout);
    }
}

static void bench_format(testing_b* b) { format(b, time_rfc3339); }
static void bench_format_date_only(testing_b* b) { format(b, time_date_only); }

static void parse(testing_b* b, so_string layout, so_string value) {
    time_time t;
    if (time_parse(layout, value, &t) != NULL) so_panic("time_bench: bad input");
    while (testing_b_loop(b)) {
        testing_keep(&value);  // hide the constant input from the optimizer
        time_parse(layout, value, &t);
        testing_keep(&t);
    }
}

static void bench_parse(testing_b* b) { parse(b, time_rfc3339, so_str("2011-11-18T15:56:35Z")); }
static void bench_parse_date_only(testing_b* b) { parse(b, time_date_only, so_str("2024-03-15")); }

// --- Clock ---

static void bench_now(testing_b* b) {
    while (testing_b_loop(b)) {
        time_time t = time_now();
        testing_keep(&t);
    }
}

static void bench_since(testing_b* b) {
    time_time start = time_now();
    while (testing_b_loop(b)) {
        sink_int = time_since(start);
    }
}

static void bench_unix_nano(testing_b* b) {
    while (testing_b_loop(b)) {
        sink_int = time_time_unix_nano(time_now());
    }
}

static void bench_until(testing_b* b) {
    time_time end = time_time_add(time_now(), time_hour);
    while (testing_b_loop(b)) {
        sink_int = time_until(end);
    }
}

static const testing_benchmark benchmarks[] = {
    {"date", bench_date},
    {"format", bench_format},
    {"format_date_only", bench_format_date_only},
    {"iso_week", bench_iso_week},
    {"now", bench_now},
    {"parse", bench_parse},
    {"parse_date_only", bench_parse_date_only},
    {"since", bench_since},
    {"unix_nano", bench_unix_nano},
    {"until", bench_until},
};

const testing_bench_suite time_benchmarks = {"time", benchmarks, so_countof(benchmarks)};
