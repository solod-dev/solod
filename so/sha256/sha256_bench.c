#include "so/sha256/sha256.h"
#include "so/testing/benchmark.h"

enum { buf_size = 8 << 10 };
static so_byte msg_buf[buf_size];

static so_bytes make_msg(so_int n) {
    for (so_int i = 0; i < n; i++) {
        msg_buf[i] = (so_byte)(i * 31 + 7);
    }
    return (so_bytes){msg_buf, n, n};
}

static void bench_sum256_64(testing_b* b) {
    so_bytes msg = make_msg(64);
    so_byte out[sha256_size];
    so_bytes dst = so_make_slice(so_bytes, out);
    testing_b_set_bytes(b, msg.len);
    while (testing_b_loop(b)) {
        so_bytes sum = sha256_sum256(dst, msg);
        testing_keep(&sum.data[0]);
    }
}

static void bench_sum256_1k(testing_b* b) {
    so_bytes msg = make_msg(1 << 10);
    so_byte out[sha256_size];
    so_bytes dst = so_make_slice(so_bytes, out);
    testing_b_set_bytes(b, msg.len);
    while (testing_b_loop(b)) {
        so_bytes sum = sha256_sum256(dst, msg);
        testing_keep(&sum.data[0]);
    }
}

static void bench_sum256_8k(testing_b* b) {
    so_bytes msg = make_msg(buf_size);
    so_byte out[sha256_size];
    so_bytes dst = so_make_slice(so_bytes, out);
    testing_b_set_bytes(b, msg.len);
    while (testing_b_loop(b)) {
        so_bytes sum = sha256_sum256(dst, msg);
        testing_keep(&sum.data[0]);
    }
}

static void bench_write_8k(testing_b* b) {
    so_bytes msg = make_msg(buf_size);
    sha256_digest d = sha256_new();
    testing_b_set_bytes(b, msg.len);
    while (testing_b_loop(b)) {
        sha256_digest_write(&d, msg);
        testing_keep(&d.h[0]);
    }
}

static void bench_algo_write_8k(testing_b* b) {
    so_bytes msg = make_msg(buf_size);
    hash_state s;
    sha256_algo.init(&s);
    testing_b_set_bytes(b, msg.len);
    while (testing_b_loop(b)) {
        sha256_algo.write(&s, msg);
        testing_keep(&s.data[0]);
    }
}

static const testing_benchmark benchmarks[] = {
    {"sum256_64", bench_sum256_64},
    {"sum256_1k", bench_sum256_1k},
    {"sum256_8k", bench_sum256_8k},
    {"write_8k", bench_write_8k},
    {"algo_write_8k", bench_algo_write_8k},
};

const testing_bench_suite sha256_benchmarks = {"sha256", benchmarks, so_countof(benchmarks)};
