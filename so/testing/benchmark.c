// Copyright 2022 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/fmt/fmt.h"
#include "so/strconv/strconv.h"
#include "so/testing/benchmark.h"
#include "so/testing/match.h"

// --- Timer ---

mem_allocator* testing_b_allocator(testing_b* b) {
    return &b->alloc;
}

void testing_b_start_timer(testing_b* b) {
    if (b->timer_on) return;
    mem_stats s = mem_tracker_stats(&b->tracker);
    b->start_allocs = s.mallocs;
    b->start_bytes = s.total_alloc;
    b->start = time_now();
    b->timer_on = true;
}

void testing_b_stop_timer(testing_b* b) {
    if (!b->timer_on) return;
    b->duration += time_since(b->start);
    mem_stats s = mem_tracker_stats(&b->tracker);
    b->net_allocs += s.mallocs - b->start_allocs;
    b->net_bytes += s.total_alloc - b->start_bytes;
    b->timer_on = false;
}

void testing_b_reset_timer(testing_b* b) {
    if (b->timer_on) {
        mem_stats s = mem_tracker_stats(&b->tracker);
        b->start_allocs = s.mallocs;
        b->start_bytes = s.total_alloc;
        b->start = time_now();
    }
    b->duration = 0;
    b->net_allocs = 0;
    b->net_bytes = 0;
}

void testing_b_set_bytes(testing_b* b, int64_t n) {
    b->bytes = n;
}

// elapsed returns the measured time, including the current timer run.
static time_duration elapsed(testing_b* b) {
    time_duration d = b->duration;
    if (b->timer_on) d += time_since(b->start);
    return d;
}

// --- Loop ---

// Don't run more than 1e9 times. This also keeps n in so_int range on 32-bit
// platforms.
#define max_predict_iters 1000000000

int64_t testing__predict_n(int64_t goal_ns, int64_t prev_iters, int64_t prev_ns, int64_t last) {
    // Round up to dodge divide by zero.
    if (prev_ns == 0) prev_ns = 1;
    // Multiply first, then divide: for very fast benchmarks prev_iters is
    // close to prev_ns, and dividing first would give 0 or 1.
    int64_t n = goal_ns * prev_iters / prev_ns;
    // Run more iterations than we think we'll need (1.2x).
    n += n / 5;
    // Don't grow too fast in case we had timing errors previously.
    if (n > 100 * last) n = 100 * last;
    // Run at least one more than last time.
    if (n < last + 1) n = last + 1;
    if (n > max_predict_iters) n = max_predict_iters;
    return n;
}

// stop_or_scale reports whether the loop should run more iterations,
// and if so, raises the target.
static bool stop_or_scale(testing_b* b) {
    time_duration t = elapsed(b);
    if (t >= b->bench_time) return false;
    int64_t prev = (int64_t)b->loop_n;
    b->loop_n = (uint64_t)testing__predict_n(b->bench_time, prev, t, prev);
    // predict_n may have capped the count; stop if it did not grow.
    return (uint64_t)prev < b->loop_n;
}

bool testing__b_loop_slow(testing_b* b) {
    if (!b->timer_on) so_panic("testing_b_loop: called with timer stopped");

    if (b->loop_n == 0) {
        // The first call: start with a fixed count, or with
        // 1 iteration to kick off the scaling.
        b->loop_n = b->bench_n > 0 ? (uint64_t)b->bench_n : 1;
        b->n = 0;
        testing_b_reset_timer(b);
        b->loop_i++;
        return true;
    }

    // A fixed count is done; otherwise scale until bench_time.
    bool more = b->bench_n > 0 ? false : stop_or_scale(b);
    if (!more) {
        testing_b_stop_timer(b);
        b->n = (so_int)b->loop_n;
        b->loop_done = true;
        return false;
    }
    b->loop_i++;
    return true;
}

// --- Running ---

// run runs fn once, which runs its loop to completion. It returns
// NULL on success, or a message describing the misuse of the loop.
static const char* run(testing_b* b, void (*fn)(testing_b* b), so_int n) {
    *b = (testing_b){.bench_n = n, .bench_time = time_second};
    b->tracker = mem_new_tracker(&mem_system);
    b->alloc = mem_tracker_as_allocator(&b->tracker);

    testing_b_start_timer(b);
    fn(b);
    testing_b_stop_timer(b);

    if (b->loop_n == 0) return "benchmark did not call testing_b_loop";
    if (!b->loop_done) return "benchmark returned before testing_b_loop returned false";
    return NULL;
}

static testing_benchmark_result result_of(const testing_b* b) {
    return (testing_benchmark_result){
        .n = b->n,
        .t = b->duration,
        .bytes = b->bytes,
        .mem_allocs = b->net_allocs,
        .mem_bytes = b->net_bytes,
    };
}

testing_benchmark_result testing_run_benchmark(void (*fn)(testing_b* b), so_int n) {
    testing_b b;
    if (run(&b, fn, n) != NULL) return (testing_benchmark_result){0};
    return result_of(&b);
}

// --- Formatting ---

// format_ns_per_op formats ns/op with 10 places before the decimal point,
// and small numbers with four significant figures. Field widths align the
// decimal point of all formats.
static so_string format_ns_per_op(so_bytes buf, double x) {
    const char* format;
    double y = x < 0 ? -x : x;
    if (y == 0 || y >= 999.95) {
        format = "%10.0f ns/op";
    } else if (y >= 99.995) {
        format = "%12.1f ns/op";
    } else if (y >= 9.9995) {
        format = "%13.2f ns/op";
    } else if (y >= 0.99995) {
        format = "%14.3f ns/op";
    } else if (y >= 0.099995) {
        format = "%15.4f ns/op";
    } else if (y >= 0.0099995) {
        format = "%16.5f ns/op";
    } else if (y >= 0.00099995) {
        format = "%17.6f ns/op";
    } else {
        format = "%18.7f ns/op";
    }
    return fmt_sprintf(buf, format, fmt_float(x));
}

so_string testing_benchmark_result_string(so_bytes buf, testing_benchmark_result r) {
    // Each part is formatted into the rest of buf, after the previous ones.
    so_int n = fmt_sprintf(buf, "%8d", fmt_int(r.n)).len;

    double ns = r.n > 0 ? (double)r.t / (double)r.n : 0;
    if (ns != 0) {
        n += fmt_sprintf(so_slice(buf, n, n), "\t").len;
        n += format_ns_per_op(so_slice(buf, n, n), ns).len;
    }

    if (r.bytes > 0 && r.t > 0 && r.n > 0) {
        double mbs = ((double)r.bytes * (double)r.n / 1e6) / ((double)r.t / 1e9);
        n += fmt_sprintf(so_slice(buf, n, n), "\t%7.2f MB/s", fmt_float(mbs)).len;
    }

    int64_t bytes_per_op = r.n > 0 ? (int64_t)(r.mem_bytes / (uint64_t)r.n) : 0;
    int64_t allocs_per_op = r.n > 0 ? (int64_t)(r.mem_allocs / (uint64_t)r.n) : 0;
    n += fmt_sprintf(so_slice(buf, n, n), "\t%8d B/op\t%8d allocs/op", fmt_int(bytes_per_op),
                     fmt_int(allocs_per_op))
             .len;
    return (so_string){buf.data, n};
}

// --- Runner ---

// goos and goarch name the target like Go's runtime.GOOS and runtime.GOARCH,
// so that tools such as benchstat can group results.
#if !__STDC_HOSTED__
#define goos "bare"
#elif defined(__APPLE__)
#define goos "darwin"
#elif defined(__linux__)
#define goos "linux"
#elif defined(_WIN32)
#define goos "windows"
#elif defined(__FreeBSD__)
#define goos "freebsd"
#elif defined(__NetBSD__)
#define goos "netbsd"
#elif defined(__OpenBSD__)
#define goos "openbsd"
#else
#define goos "unknown"
#endif

#if defined(__x86_64__) || defined(_M_X64)
#define goarch "amd64"
#elif defined(__aarch64__) || defined(_M_ARM64)
#define goarch "arm64"
#elif defined(__i386__) || defined(_M_IX86)
#define goarch "386"
#elif defined(__riscv) && __riscv_xlen == 64
#define goarch "riscv64"
#elif defined(__wasm32__)
#define goarch "wasm"
#else
#define goarch "unknown"
#endif

typedef struct {
    so_int n;
    const char* filter;
} options;

// run_suite runs the selected benchmarks of a suite, padding the names to
// width. Returns false if any benchmark failed.
static bool run_suite(const testing_bench_suite* suite, options opts, so_int width) {
    so_int ran = 0, failed = 0;
    for (so_int i = 0; i < suite->len; i++) {
        const testing_benchmark* bench = &suite->benchmarks[i];
        if (!testing__matches(suite->name, bench->name, opts.filter)) continue;
        ran++;

        so_byte name_buf[256];
        so_string name = fmt_sprintf(so_make_slice(so_bytes, name_buf), "%s.%s", fmt_str(so_make_string(suite->name)),
                                     fmt_str(so_make_string(bench->name)));

        testing_b b;
        const char* msg = run(&b, bench->fn, opts.n);
        if (msg != NULL) {
            failed++;
            fmt_printf("--- FAIL: %s\n    %s\n", fmt_str(name), fmt_str(so_make_string(msg)));
            continue;
        }
        so_byte res_buf[128];
        so_string res = testing_benchmark_result_string(so_make_slice(so_bytes, res_buf), result_of(&b));
        fmt_printf("%-*s\t%s\n", fmt_int(width), fmt_str(name), fmt_str(res));
    }
    if (ran == 0) return true;

    if (failed > 0) {
        fmt_printf("FAIL %s (%d benchmarks, %d failed)\n", fmt_str(so_make_string(suite->name)), fmt_int(ran),
                   fmt_int(failed));
    } else {
        fmt_printf("ok   %s (%d benchmarks)\n", fmt_str(so_make_string(suite->name)), fmt_int(ran));
    }
    return failed == 0;
}

int testing_bench_main(int argc, char** argv, const testing_bench_suite* suites, so_int len) {
    options opts = {0};
    for (int i = 1; i < argc; i++) {
        so_string arg = so_make_string(argv[i]);
        if (so_string_eq(arg, so_str("-n"))) {
            int64_t n = 0;
            if (i + 1 >= argc || strconv_parse_int(so_make_string(argv[i + 1]), 10, 0, &n) != NULL || n <= 0) {
                fmt_printf("-n: want a positive iteration count\n");
                return 2;
            }
            opts.n = (so_int)n;
            i++;
        } else {
            opts.filter = argv[i];
        }
    }

    // Align the results: find the longest selected name.
    so_int width = 0;
    for (so_int i = 0; i < len; i++) {
        for (so_int j = 0; j < suites[i].len; j++) {
            const char* name = suites[i].benchmarks[j].name;
            if (!testing__matches(suites[i].name, name, opts.filter)) continue;
            so_int w = so_make_string(suites[i].name).len + 1 + so_make_string(name).len;
            if (w > width) width = w;
        }
    }

    fmt_printf("os: %s\narch: %s\n", fmt_str(so_str(goos)), fmt_str(so_str(goarch)));
    bool ok = true;
    for (so_int i = 0; i < len; i++) {
        if (!run_suite(&suites[i], opts, width)) ok = false;
    }
    fmt_printf(ok ? "PASS\n" : "FAIL\n");
    return ok ? 0 : 1;
}
