#include "so/binary/binary.h"
#include "so/testing/benchmark.h"

static volatile uint64_t sink;

enum { buf_size = 4 << 10 };
static so_byte buf[buf_size];

static void fill_buf(void) {
    for (so_int i = 0; i < buf_size; i++) {
        buf[i] = (so_byte)i;
    }
}

// --- Big-endian ---

static void bench_be_uint64(testing_b* b) {
    fill_buf();
    testing_b_set_bytes(b, buf_size);
    so_bytes s = so_make_slice(so_bytes, buf);
    uint64_t sum = 0;
    while (testing_b_loop(b)) {
        testing_keep(&buf[0]);
        for (so_int i = 0; i < buf_size; i += 8) {
            sum += binary_be_uint64(so_slice(s, i, buf_size));
        }
    }
    sink = sum;
}

static void bench_be_put_uint64(testing_b* b) {
    testing_b_set_bytes(b, buf_size);
    so_bytes s = so_make_slice(so_bytes, buf);
    while (testing_b_loop(b)) {
        for (so_int i = 0; i < buf_size; i += 8) {
            binary_be_put_uint64(so_slice(s, i, buf_size), (uint64_t)i);
        }
        testing_keep(&buf[0]);
    }
}

static void bench_be_append_uint64(testing_b* b) {
    testing_b_set_bytes(b, buf_size);
    while (testing_b_loop(b)) {
        so_bytes s = {buf, 0, buf_size};
        for (so_int i = 0; i < buf_size; i += 8) {
            s = binary_be_append_uint64(s, (uint64_t)i);
        }
        testing_keep(&s);
    }
}

// --- Little-endian ---

static void bench_le_uint64(testing_b* b) {
    fill_buf();
    testing_b_set_bytes(b, buf_size);
    so_bytes s = so_make_slice(so_bytes, buf);
    uint64_t sum = 0;
    while (testing_b_loop(b)) {
        testing_keep(&buf[0]);
        for (so_int i = 0; i < buf_size; i += 8) {
            sum += binary_le_uint64(so_slice(s, i, buf_size));
        }
    }
    sink = sum;
}

static void bench_le_put_uint64(testing_b* b) {
    testing_b_set_bytes(b, buf_size);
    so_bytes s = so_make_slice(so_bytes, buf);
    while (testing_b_loop(b)) {
        for (so_int i = 0; i < buf_size; i += 8) {
            binary_le_put_uint64(so_slice(s, i, buf_size), (uint64_t)i);
        }
        testing_keep(&buf[0]);
    }
}

static void bench_le_append_uint64(testing_b* b) {
    testing_b_set_bytes(b, buf_size);
    while (testing_b_loop(b)) {
        so_bytes s = {buf, 0, buf_size};
        for (so_int i = 0; i < buf_size; i += 8) {
            s = binary_le_append_uint64(s, (uint64_t)i);
        }
        testing_keep(&s);
    }
}

static const testing_benchmark benchmarks[] = {
    {"be_uint64", bench_be_uint64},
    {"be_put_uint64", bench_be_put_uint64},
    {"be_append_uint64", bench_be_append_uint64},
    {"le_uint64", bench_le_uint64},
    {"le_put_uint64", bench_le_put_uint64},
    {"le_append_uint64", bench_le_append_uint64},
};

const testing_bench_suite binary_benchmarks = {"binary", benchmarks, so_countof(benchmarks)};
