#include "so/strconv/strconv.h"
#include "so/testing/benchmark.h"

static volatile so_int sink_int;
static volatile double sink_float;

// --- Parsing ---

static void parse_float(testing_b* b, so_string s) {
    while (testing_b_loop(b)) {
        testing_keep(&s);  // hide the constant input from the optimizer
        double f;
        strconv_parse_float(s, 64, &f);
        sink_float += f;
    }
}

static void bench_atof64_decimal(testing_b* b) { parse_float(b, so_str("33909")); }
static void bench_atof64_float(testing_b* b) { parse_float(b, so_str("339.7784")); }
static void bench_atof64_exp(testing_b* b) { parse_float(b, so_str("-5.09e75")); }
static void bench_atof64_big(testing_b* b) { parse_float(b, so_str("1844674407370955")); }

static void parse_int(testing_b* b, so_string s) {
    while (testing_b_loop(b)) {
        testing_keep(&s);
        int64_t n;
        strconv_parse_int(s, 10, 64, &n);
        sink_int += (so_int)n;
    }
}

static void bench_parse_int_7bit(testing_b* b) { parse_int(b, so_str("127")); }
static void bench_parse_int_26bit(testing_b* b) { parse_int(b, so_str("67108863")); }
static void bench_parse_int_31bit(testing_b* b) { parse_int(b, so_str("2147483647")); }
static void bench_parse_int_56bit(testing_b* b) { parse_int(b, so_str("72057594037927935")); }
static void bench_parse_int_62bit(testing_b* b) { parse_int(b, so_str("4611686018427387903")); }

// --- Formatting ---

static void format_float(testing_b* b, double f, char fmt) {
    so_byte buf[64];
    while (testing_b_loop(b)) {
        testing_keep(&f);
        so_string s = strconv_format_float(so_make_slice(so_bytes, buf), f, fmt, -1, 64);
        sink_int += s.len;
    }
}

static void bench_format_float_decimal(testing_b* b) { format_float(b, 33909, 'f'); }
static void bench_format_float_float(testing_b* b) { format_float(b, 339.7784, 'f'); }
static void bench_format_float_exp(testing_b* b) { format_float(b, -5.09e75, 'e'); }
static void bench_format_float_big(testing_b* b) { format_float(b, 1844674407370955, 'f'); }

static void format_int(testing_b* b, int64_t n) {
    so_byte buf[64];
    while (testing_b_loop(b)) {
        testing_keep(&n);
        so_string s = strconv_format_int(so_make_slice(so_bytes, buf), n, 10);
        sink_int += s.len;
    }
}

static void bench_format_int_7bit(testing_b* b) { format_int(b, (1LL << 7) - 1); }
static void bench_format_int_26bit(testing_b* b) { format_int(b, (1LL << 26) - 1); }
static void bench_format_int_31bit(testing_b* b) { format_int(b, (1LL << 31) - 1); }
static void bench_format_int_56bit(testing_b* b) { format_int(b, (1LL << 56) - 1); }
static void bench_format_int_62bit(testing_b* b) { format_int(b, (1LL << 62) - 1); }

static const testing_benchmark benchmarks[] = {
    {"atof64_decimal", bench_atof64_decimal},
    {"atof64_float", bench_atof64_float},
    {"atof64_exp", bench_atof64_exp},
    {"atof64_big", bench_atof64_big},
    {"parse_int_7bit", bench_parse_int_7bit},
    {"parse_int_26bit", bench_parse_int_26bit},
    {"parse_int_31bit", bench_parse_int_31bit},
    {"parse_int_56bit", bench_parse_int_56bit},
    {"parse_int_62bit", bench_parse_int_62bit},
    {"format_float_decimal", bench_format_float_decimal},
    {"format_float_float", bench_format_float_float},
    {"format_float_exp", bench_format_float_exp},
    {"format_float_big", bench_format_float_big},
    {"format_int_7bit", bench_format_int_7bit},
    {"format_int_26bit", bench_format_int_26bit},
    {"format_int_31bit", bench_format_int_31bit},
    {"format_int_56bit", bench_format_int_56bit},
    {"format_int_62bit", bench_format_int_62bit},
};

const testing_bench_suite strconv_benchmarks = {"strconv", benchmarks, so_countof(benchmarks)};
