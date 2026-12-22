#include "so/crand/crand.h"
#include "so/testing/benchmark.h"

static volatile so_string sink;

enum { large_size = 4 << 10 };
static so_byte buf[large_size];

static void read_bytes(testing_b* b, so_int size) {
    so_bytes dst = {buf, size, size};
    testing_b_set_bytes(b, size);
    while (testing_b_loop(b)) {
        crand_read(dst);
        testing_keep(&buf[0]);
    }
}

static void bench_read_32(testing_b* b) { read_bytes(b, 32); }
static void bench_read_4k(testing_b* b) { read_bytes(b, large_size); }

static void bench_text(testing_b* b) {
    so_byte dst[crand_text_len];
    so_bytes s = so_make_slice(so_bytes, dst);
    while (testing_b_loop(b)) {
        sink = crand_text(s);
    }
}

static const testing_benchmark benchmarks[] = {
    {"read_32", bench_read_32},
    {"read_4k", bench_read_4k},
    {"text", bench_text},
};

const testing_bench_suite crand_benchmarks = {"crand", benchmarks, so_countof(benchmarks)};
