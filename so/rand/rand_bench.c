#include "so/rand/rand.h"
#include "so/testing/benchmark.h"

static volatile uint64_t sink;

static void bench_source_uint64(testing_b* b) {
    rand_pcg s = rand_new_pcg(1, 2);
    uint64_t t = 0;
    while (testing_b_loop(b)) {
        t += rand_pcg_uint64(&s);
    }
    sink = t;
}

static void bench_global_uint64(testing_b* b) {
    rand_rand* r = rand_global();
    uint64_t t = 0;
    while (testing_b_loop(b)) {
        t += rand_rand_uint64(r);
    }
    sink = t;
}

static void bench_uint64(testing_b* b) {
    rand_pcg pcg = rand_new_pcg(1, 2);
    rand_rand r = rand_new(rand_pcg_as_source(&pcg));
    uint64_t t = 0;
    while (testing_b_loop(b)) {
        t += rand_rand_uint64(&r);
    }
    sink = t;
}

static void int64n(testing_b* b, int64_t n) {
    rand_pcg pcg = rand_new_pcg(1, 2);
    rand_rand r = rand_new(rand_pcg_as_source(&pcg));
    int64_t t = 0;
    while (testing_b_loop(b)) {
        t += rand_rand_int64n(&r, n);
    }
    sink = (uint64_t)t;
}

static void bench_int64n_1e9(testing_b* b) { int64n(b, 1000000000LL); }
static void bench_int64n_1e18(testing_b* b) { int64n(b, 1000000000000000000LL); }
static void bench_int64n_4e18(testing_b* b) { int64n(b, 4000000000000000000LL); }

static void bench_float64(testing_b* b) {
    rand_pcg pcg = rand_new_pcg(1, 2);
    rand_rand r = rand_new(rand_pcg_as_source(&pcg));
    double t = 0;
    while (testing_b_loop(b)) {
        t += rand_rand_float64(&r);
    }
    sink = (uint64_t)t;
}

static const testing_benchmark benchmarks[] = {
    {"source_uint64", bench_source_uint64},
    {"global_uint64", bench_global_uint64},
    {"uint64", bench_uint64},
    {"int64n_1e9", bench_int64n_1e9},
    {"int64n_1e18", bench_int64n_1e18},
    {"int64n_4e18", bench_int64n_4e18},
    {"float64", bench_float64},
};

const testing_bench_suite rand_benchmarks = {"rand", benchmarks, so_countof(benchmarks)};
