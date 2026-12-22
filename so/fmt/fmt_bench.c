#include "so/fmt/fmt.h"
#include "so/testing/benchmark.h"

static volatile so_string sink;
static so_error* volatile sink_err;

static void bench_sprintf_string(testing_b* b) {
    so_byte buf[64];
    so_bytes dst = so_make_slice(so_bytes, buf);
    so_string s = so_str("hello");
    while (testing_b_loop(b)) {
        testing_keep(&s);
        sink = fmt_sprintf(dst, "%s", fmt_str(s));
        testing_keep(&buf[0]);
    }
}

static void bench_sprintf_int(testing_b* b) {
    so_byte buf[64];
    so_bytes dst = so_make_slice(so_bytes, buf);
    int64_t n = 123456;
    while (testing_b_loop(b)) {
        testing_keep(&n);
        sink = fmt_sprintf(dst, "%d", fmt_int(n));
        testing_keep(&buf[0]);
    }
}

static void bench_sprintf_float(testing_b* b) {
    so_byte buf[64];
    so_bytes dst = so_make_slice(so_bytes, buf);
    double f = 5.23184;
    while (testing_b_loop(b)) {
        testing_keep(&f);
        sink = fmt_sprintf(dst, "%g", fmt_float(f));
        testing_keep(&buf[0]);
    }
}

static void bench_sprintf_many(testing_b* b) {
    so_byte buf[128];
    so_bytes dst = so_make_slice(so_bytes, buf);
    while (testing_b_loop(b)) {
        sink = fmt_sprintf(dst, "%2d/%2d/%2d %d:%d:%d %s %s\n", fmt_int(3), fmt_int(4), fmt_int(5), fmt_int(11),
                           fmt_int(12), fmt_int(13), fmt_str(so_str("hello")), fmt_str(so_str("world")));
        testing_keep(&buf[0]);
    }
}

static void bench_fprintf_many(testing_b* b) {
    io_writer w = io_discard;
    testing_keep(&w);
    while (testing_b_loop(b)) {
        sink_err = fmt_fprintf(w, "%2d/%2d/%2d %d:%d:%d %s %s\n", fmt_int(3), fmt_int(4), fmt_int(5), fmt_int(11),
                               fmt_int(12), fmt_int(13), fmt_str(so_str("hello")), fmt_str(so_str("world")));
    }
}

static void bench_sprintln(testing_b* b) {
    so_byte buf[64];
    so_bytes dst = so_make_slice(so_bytes, buf);
    so_string s = so_str("item");
    int64_t n = 42;
    double f = 3.14;
    bool ok = true;
    while (testing_b_loop(b)) {
        testing_keep(&n);
        sink = fmt_sprintln(dst, fmt_str(s), fmt_int(n), fmt_float(f), fmt_bool(ok));
        testing_keep(&buf[0]);
    }
}

static const testing_benchmark benchmarks[] = {
    {"sprintf_string", bench_sprintf_string},
    {"sprintf_int", bench_sprintf_int},
    {"sprintf_float", bench_sprintf_float},
    {"sprintf_many", bench_sprintf_many},
    {"fprintf_many", bench_fprintf_many},
    {"sprintln", bench_sprintln},
};

const testing_bench_suite fmt_benchmarks = {"fmt", benchmarks, so_countof(benchmarks)};
