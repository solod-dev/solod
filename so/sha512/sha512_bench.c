#include "so/sha512/sha512.h"
#include "so/testing/benchmark.h"

enum { buf_size = 8 << 10 };
static so_byte msg_buf[buf_size];

static so_bytes make_msg(so_int n) {
    for (so_int i = 0; i < n; i++) {
        msg_buf[i] = (so_byte)(i * 31 + 7);
    }
    return (so_bytes){msg_buf, n, n};
}

static void bench_sum512_64(testing_b* b) {
    so_bytes msg = make_msg(64);
    so_byte out[sha512_size];
    so_bytes dst = so_make_slice(so_bytes, out);
    testing_b_set_bytes(b, msg.len);
    while (testing_b_loop(b)) {
        so_bytes sum = sha512_sum512(dst, msg);
        testing_keep(&sum.data[0]);
    }
}

static void bench_sum512_1k(testing_b* b) {
    so_bytes msg = make_msg(1 << 10);
    so_byte out[sha512_size];
    so_bytes dst = so_make_slice(so_bytes, out);
    testing_b_set_bytes(b, msg.len);
    while (testing_b_loop(b)) {
        so_bytes sum = sha512_sum512(dst, msg);
        testing_keep(&sum.data[0]);
    }
}

static void bench_sum512_8k(testing_b* b) {
    so_bytes msg = make_msg(buf_size);
    so_byte out[sha512_size];
    so_bytes dst = so_make_slice(so_bytes, out);
    testing_b_set_bytes(b, msg.len);
    while (testing_b_loop(b)) {
        so_bytes sum = sha512_sum512(dst, msg);
        testing_keep(&sum.data[0]);
    }
}

static void bench_sum384_8k(testing_b* b) {
    so_bytes msg = make_msg(buf_size);
    so_byte out[sha512_size384];
    so_bytes dst = so_make_slice(so_bytes, out);
    testing_b_set_bytes(b, msg.len);
    while (testing_b_loop(b)) {
        so_bytes sum = sha512_sum384(dst, msg);
        testing_keep(&sum.data[0]);
    }
}

static void bench_write_8k(testing_b* b) {
    so_bytes msg = make_msg(buf_size);
    sha512_digest d = sha512_new();
    testing_b_set_bytes(b, msg.len);
    while (testing_b_loop(b)) {
        sha512_digest_write(&d, msg);
        testing_keep(&d.h[0]);
    }
}

static void bench_algo_write_8k(testing_b* b) {
    so_bytes msg = make_msg(buf_size);
    hash_state s;
    sha512_algo.init(&s);
    testing_b_set_bytes(b, msg.len);
    while (testing_b_loop(b)) {
        sha512_algo.write(&s, msg);
        testing_keep(&s.data[0]);
    }
}

static const testing_benchmark benchmarks[] = {
    {"sum512_64", bench_sum512_64},
    {"sum512_1k", bench_sum512_1k},
    {"sum512_8k", bench_sum512_8k},
    {"sum384_8k", bench_sum384_8k},
    {"write_8k", bench_write_8k},
    {"algo_write_8k", bench_algo_write_8k},
};

const testing_bench_suite sha512_benchmarks = {"sha512", benchmarks, so_countof(benchmarks)};
