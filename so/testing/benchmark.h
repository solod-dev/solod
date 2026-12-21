// Package testing benchmarks measure the time and memory allocations of code.
// Unlike the test harness (testing.h), they depend on time and fmt.
//
// A benchmark is a static function taking a testing_b pointer. It runs the
// code to measure in a testing_b_loop loop:
//
//	static void bench_index(testing_b* b) {
//	    so_string s = ...;  // setup is not measured
//	    while (testing_b_loop(b)) {
//	        sink = strings_index(s, so_str("x"));
//	    }
//	    // cleanup is not measured
//	}
//
// testing_b_loop resets the timer the first time it is called, and stops it
// when it returns false. The benchmark function runs once: testing_b_loop
// keeps returning true until the loop has run for about a second.
//
// The C optimizer may delete measured work whose result is unused. Assign the
// result to a volatile sink, or pass its address to testing_keep:
//
//	while (testing_b_loop(b)) {
//	    bytes_buffer_reset(&buf);
//	    testing_keep(&buf);
//	}
#pragma once

#include "so/builtin/builtin.h"
#include "so/mem/mem.h"
#include "so/time/time.h"

// testing_b is the state of a running benchmark.
// The fields are private, except n.
typedef struct testing_b {
    // n is the number of iterations that ran,
    // set when testing_b_loop returns false.
    so_int n;

    // Iteration target: a fixed count, or 0 to run for bench_time.
    so_int bench_n;
    time_duration bench_time;

    // testing_b_loop state: it returns true while loop_i < loop_n.
    uint64_t loop_i;
    uint64_t loop_n;
    bool loop_done;

    // Timer, and allocation counters at the last timer start.
    bool timer_on;
    time_time start;
    time_duration duration;
    uint64_t start_allocs;
    uint64_t start_bytes;
    uint64_t net_allocs;
    uint64_t net_bytes;

    int64_t bytes;  // set by testing_b_set_bytes
    mem_tracker tracker;
    mem_allocator alloc;
} testing_b;

bool testing__b_loop_slow(testing_b* b);

// testing_b_loop returns true as long as the benchmark should keep running.
// See the package comment for the loop structure. The benchmark function
// must not return before testing_b_loop returns false.
static inline bool testing_b_loop(testing_b* b) {
    // The fast path. The first call (0 < 0) and the end
    // of the current target take the slow path.
    if (b->loop_i < b->loop_n) {
        b->loop_i++;
        return true;
    }
    return testing__b_loop_slow(b);
}

// testing_b_allocator returns an allocator for the benchmark to use.
// Its allocations are reported as B/op and allocs/op.
mem_allocator* testing_b_allocator(testing_b* b);

// testing_b_start_timer starts timing the benchmark. testing_b_loop starts
// the timer, so this is only needed after testing_b_stop_timer.
void testing_b_start_timer(testing_b* b);

// testing_b_stop_timer stops timing the benchmark, to exclude work
// such as per-iteration setup from the measurement.
void testing_b_stop_timer(testing_b* b);

// testing_b_reset_timer zeroes the elapsed time and allocation counters.
// It does not change whether the timer is running.
void testing_b_reset_timer(testing_b* b);

// testing_b_set_bytes records the number of bytes processed in a single
// iteration. If it is called, the benchmark reports MB/s.
void testing_b_set_bytes(testing_b* b, int64_t n);

// testing_keep makes the optimizer treat the value at p as used and as
// possibly changed, but emits no instructions. Call it on a result to keep
// its computation from being deleted, or on a constant input to keep the
// measured work from being folded or hoisted out of the loop.
#define testing_keep(p) __asm__ volatile("" : "+r,m"(*(p)) : : "memory")

// --- Results ---

// testing_benchmark_result holds the results of a benchmark run.
typedef struct testing_benchmark_result {
    so_int n;             // number of iterations
    time_duration t;      // total time
    int64_t bytes;        // bytes processed in one iteration
    uint64_t mem_allocs;  // total number of allocations
    uint64_t mem_bytes;   // total bytes allocated
} testing_benchmark_result;

// testing_benchmark_result_string formats r into buf as a tab-separated line
// of the benchmark format, without the name and the newline:
//
//	  1000000        1234 ns/op    12.34 MB/s        16 B/op         1 allocs/op
//
// MB/s is included only if bytes is set. The result is truncated if it does
// not fit into buf; 128 bytes is always enough.
so_string testing_benchmark_result_string(so_bytes buf, testing_benchmark_result r);

// testing_run_benchmark runs fn and returns the results. If n > 0, the loop
// runs exactly n iterations, otherwise it runs for about a second. If fn
// misuses testing_b_loop, the result is zero.
testing_benchmark_result testing_run_benchmark(void (*fn)(testing_b* b), so_int n);

// --- Registration and running ---

// testing_benchmark is a named benchmark function.
typedef struct testing_benchmark {
    const char* name;
    void (*fn)(testing_b* b);
} testing_benchmark;

// testing_bench_suite is the list of benchmarks of one package.
typedef struct testing_bench_suite {
    const char* name;
    const testing_benchmark* benchmarks;
    so_int len;
} testing_bench_suite;

// testing_bench_main runs the benchmarks of every suite, prints a result line
// for each, and returns the exit status (0 if no benchmark failed).
// Arguments: "-n N" runs exactly N iterations of each benchmark; any other
// argument selects the benchmarks whose full name ("pkg.name") starts with it.
int testing_bench_main(int argc, char** argv, const testing_bench_suite* suites, so_int len);

// --- Internals ---

// testing__predict_n returns the iteration count for the next run, given that
// prev_iters iterations took prev_ns, to reach goal_ns. last is the previous
// count. Exposed for tests.
int64_t testing__predict_n(int64_t goal_ns, int64_t prev_iters, int64_t prev_ns, int64_t last);
