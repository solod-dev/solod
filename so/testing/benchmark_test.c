#include "so/testing/benchmark.h"
#include "so/testing/testing.h"

// Benchmarks run with a fixed iteration count, so the results other than
// time are deterministic.

static so_int body_runs;

static void bench_count(testing_b* b) {
    while (testing_b_loop(b)) body_runs++;
}

static void test_fixed_n(testing_t* t) {
    body_runs = 0;
    testing_benchmark_result r = testing_run_benchmark(bench_count, 7);
    testing_want_equal(t, r.n, 7);
    testing_want_equal(t, body_runs, 7);
    testing_want_true(t, r.t >= 0);
}

static void bench_alloc(testing_b* b) {
    mem_allocator* a = testing_b_allocator(b);
    // Setup and cleanup are not measured.
    void* setup = mem_alloc(a, 1000, 1);
    testing_b_set_bytes(b, 64);
    while (testing_b_loop(b)) {
        void* p = mem_alloc(a, 16, 8);
        mem_free(a, p, 16, 8);
    }
    mem_free(a, setup, 1000, 1);
}

static void test_allocs(testing_t* t) {
    testing_benchmark_result r = testing_run_benchmark(bench_alloc, 100);
    testing_want_equal(t, r.n, 100);
    testing_want_equal(t, r.bytes, 64);
    testing_want_equal(t, r.mem_allocs, 100);
    testing_want_equal(t, r.mem_bytes, 1600);
}

static void bench_stop_timer(testing_b* b) {
    mem_allocator* a = testing_b_allocator(b);
    while (testing_b_loop(b)) {
        // Unmeasured per-iteration setup.
        testing_b_stop_timer(b);
        void* p = mem_alloc(a, 100, 1);
        mem_free(a, p, 100, 1);
        testing_b_start_timer(b);

        p = mem_alloc(a, 8, 8);
        mem_free(a, p, 8, 8);
    }
}

static void test_stop_timer(testing_t* t) {
    testing_benchmark_result r = testing_run_benchmark(bench_stop_timer, 10);
    testing_want_equal(t, r.n, 10);
    testing_want_equal(t, r.mem_allocs, 10);
    testing_want_equal(t, r.mem_bytes, 80);
}

static void bench_no_loop(testing_b* b) {
    (void)b;
}

static void bench_early_return(testing_b* b) {
    while (testing_b_loop(b)) return;
}

static void test_misuse(testing_t* t) {
    // A misused loop gives a zero result.
    testing_want_equal(t, testing_run_benchmark(bench_no_loop, 5).n, 0);
    testing_want_equal(t, testing_run_benchmark(bench_early_return, 5).n, 0);
}

static void test_predict_n(testing_t* t) {
    static const struct {
        int64_t goal_ns, prev_iters, prev_ns, last, want;
    } tests[] = {
        // Fast first run: grow at most 100x.
        {1000000000, 1, 0, 1, 100},
        {1000000000, 100, 1000000, 100, 10000},
        // Aim for 1.2x the goal.
        {1000000000, 10000, 1000000000 / 2, 10000, 24000},
        // At least one more than last.
        {1000000000, 10, 10000000000, 10, 11},
        // At most 1e9.
        {1000000000, 100000000, 100000000, 100000000, 1000000000},
    };
    for (so_int i = 0; i < so_countof(tests); i++) {
        testing_row(t, i);
        testing_want_equal(
            t, testing__predict_n(tests[i].goal_ns, tests[i].prev_iters, tests[i].prev_ns, tests[i].last),
            tests[i].want);
    }
}

static void test_result_string(testing_t* t) {
    static const struct {
        testing_benchmark_result r;
        const char* want;
    } tests[] = {
        {
            {.n = 1000, .t = 1234000, .mem_allocs = 1000, .mem_bytes = 16000},
            "    1000        1234 ns/op        16 B/op         1 allocs/op",
        },
        {
            {.n = 1000, .t = 12500, .bytes = 16},
            "    1000          12.50 ns/op  1280.00 MB/s         0 B/op         0 allocs/op",
        },
        {
            {0},
            "       0         0 B/op         0 allocs/op",
        },
    };
    for (so_int i = 0; i < so_countof(tests); i++) {
        testing_row(t, i);
        so_byte buf[128];
        so_string got = testing_benchmark_result_string(so_make_slice(so_bytes, buf), tests[i].r);
        testing_want_equal(t, got, so_make_string(tests[i].want));
    }
}

static const testing_test tests[] = {
    {"fixed_n", test_fixed_n},
    {"allocs", test_allocs},
    {"stop_timer", test_stop_timer},
    {"misuse", test_misuse},
    {"predict_n", test_predict_n},
    {"result_string", test_result_string},
};

const testing_suite testing_benchmark_tests = {"testing_benchmark", tests, so_countof(tests)};
