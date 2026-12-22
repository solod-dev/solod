#include "so/slog/slog.h"
#include "so/testing/benchmark.h"

static volatile so_int sink;

static so_error err_fail = errors_new("fail");
static const so_string test_msg = so_str("Test logging, but use a somewhat realistic message length.");
static const so_string test_str = so_str("7e3b3b2aaeff56a7108fe11e154200dd/7819479873059528190");

static so_error* discard_write(void* self, so_bytes p, so_int* n) {
    (void)self;
    testing_keep(p.data);
    sink = p.len;
    *n = p.len;
    return NULL;
}

static io_writer discard_writer(void) {
    return (io_writer){NULL, discard_write};
}

static bool noop_enabled(void* self, slog_level level) {
    (void)self;
    (void)level;
    return true;
}

static so_error* noop_handle(void* self, const slog_record* r) {
    (void)self;
    if (r->attrs.len > 0) testing_keep(r->attrs.data);
    sink = r->message.len + r->attrs.len;
    return NULL;
}

static void bench_disabled(testing_b* b) {
    slog_text_handler th = slog_new_text_handler(discard_writer(), slog_level_info);
    slog_logger log = slog_new(slog_text_handler_as_handler(&th));
    time_time t = time_date(2022, time_may, 1, 0, 0, 0, 0, time_utc);
    while (testing_b_loop(b)) {
        testing_keep(&th.level);
        slog_logger_debug(
            &log, test_msg,
            slog_attrs_of(slog_string(so_str("string"), test_str), slog_int(so_str("status"), 32768),
                          slog_duration(so_str("duration"), 23 * time_second), slog_time(so_str("time"), t),
                          slog_err(so_str("error"), &err_fail)));
    }
}

static void bench_noop_attrs(testing_b* b) {
    slog_logger log = slog_new((slog_handler){NULL, noop_enabled, noop_handle});
    time_time t = time_date(2022, time_may, 1, 0, 0, 0, 0, time_utc);
    while (testing_b_loop(b)) {
        slog_logger_info(
            &log, test_msg,
            slog_attrs_of(slog_string(so_str("string"), test_str), slog_int(so_str("status"), 32768),
                          slog_duration(so_str("duration"), 23 * time_second), slog_time(so_str("time"), t),
                          slog_err(so_str("error"), &err_fail)));
    }
}

static void bench_text_no_attrs(testing_b* b) {
    slog_text_handler th = slog_new_text_handler(discard_writer(), slog_level_info);
    slog_logger log = slog_new(slog_text_handler_as_handler(&th));
    while (testing_b_loop(b)) {
        slog_logger_info(&log, so_str("hello"), (slog_attrs){0});
    }
}

static void bench_text_attrs(testing_b* b) {
    slog_text_handler th = slog_new_text_handler(discard_writer(), slog_level_info);
    slog_logger log = slog_new(slog_text_handler_as_handler(&th));
    time_time t = time_date(2022, time_may, 1, 0, 0, 0, 0, time_utc);
    while (testing_b_loop(b)) {
        slog_logger_info(
            &log, test_msg,
            slog_attrs_of(slog_string(so_str("string"), test_str), slog_int(so_str("status"), 32768),
                          slog_duration(so_str("duration"), 23 * time_second), slog_time(so_str("time"), t),
                          slog_err(so_str("error"), &err_fail)));
    }
}

static const testing_benchmark benchmarks[] = {
    {"disabled", bench_disabled},
    {"noop_attrs", bench_noop_attrs},
    {"text_no_attrs", bench_text_no_attrs},
    {"text_attrs", bench_text_attrs},
};

const testing_bench_suite slog_benchmarks = {"slog", benchmarks, so_countof(benchmarks)};
