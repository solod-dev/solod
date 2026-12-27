#include "so/hmac/hmac.h"
#include "so/sha256/sha256.h"
#include "so/sha512/sha512.h"
#include "so/testing/benchmark.h"

enum { buf_size = 1 << 10 };
static so_byte msg_buf[buf_size];
static so_byte key_buf[32];

static so_bytes make_msg(so_int n) {
    for (so_int i = 0; i < n; i++) {
        msg_buf[i] = (so_byte)(i * 31 + 7);
    }
    return (so_bytes){msg_buf, n, n};
}

static so_bytes make_key(void) {
    for (so_int i = 0; i < so_countof(key_buf); i++) {
        key_buf[i] = (so_byte)(i * 17 + 3);
    }
    return so_make_slice(so_bytes, key_buf);
}

static void bench_sha256_64(testing_b* b) {
    so_bytes key = make_key();
    so_bytes msg = make_msg(64);
    so_byte out[sha256_size];
    so_bytes dst = so_make_slice(so_bytes, out);
    testing_b_set_bytes(b, msg.len);
    while (testing_b_loop(b)) {
        hmac_mac h = hmac_new(&sha256_algo, key);
        hmac_mac_write(&h, msg);
        so_bytes tag = hmac_mac_sum(&h, dst);
        testing_keep(&tag.data[0]);
    }
}

static void bench_sha256_1k(testing_b* b) {
    so_bytes key = make_key();
    so_bytes msg = make_msg(buf_size);
    so_byte out[sha256_size];
    so_bytes dst = so_make_slice(so_bytes, out);
    testing_b_set_bytes(b, msg.len);
    while (testing_b_loop(b)) {
        hmac_mac h = hmac_new(&sha256_algo, key);
        hmac_mac_write(&h, msg);
        so_bytes tag = hmac_mac_sum(&h, dst);
        testing_keep(&tag.data[0]);
    }
}

static void bench_sha256_reuse_64(testing_b* b) {
    so_bytes key = make_key();
    so_bytes msg = make_msg(64);
    hmac_mac h = hmac_new(&sha256_algo, key);
    so_byte out[sha256_size];
    so_bytes dst = so_make_slice(so_bytes, out);
    testing_b_set_bytes(b, msg.len);
    while (testing_b_loop(b)) {
        hmac_mac_reset(&h);
        hmac_mac_write(&h, msg);
        so_bytes tag = hmac_mac_sum(&h, dst);
        testing_keep(&tag.data[0]);
    }
}

static void bench_sha512_1k(testing_b* b) {
    so_bytes key = make_key();
    so_bytes msg = make_msg(buf_size);
    so_byte out[sha512_size];
    so_bytes dst = so_make_slice(so_bytes, out);
    testing_b_set_bytes(b, msg.len);
    while (testing_b_loop(b)) {
        hmac_mac h = hmac_new(&sha512_algo, key);
        hmac_mac_write(&h, msg);
        so_bytes tag = hmac_mac_sum(&h, dst);
        testing_keep(&tag.data[0]);
    }
}

static void bench_equal_32(testing_b* b) {
    so_byte m1[sha256_size], m2[sha256_size];
    for (so_int i = 0; i < sha256_size; i++) {
        m1[i] = (so_byte)i;
        m2[i] = (so_byte)i;
    }
    so_bytes s1 = so_make_slice(so_bytes, m1);
    so_bytes s2 = so_make_slice(so_bytes, m2);
    bool sink = false;
    while (testing_b_loop(b)) {
        sink = hmac_equal(s1, s2);
        testing_keep(&sink);
    }
}

static const testing_benchmark benchmarks[] = {
    {"sha256_64", bench_sha256_64},
    {"sha256_1k", bench_sha256_1k},
    {"sha256_reuse_64", bench_sha256_reuse_64},
    {"sha512_1k", bench_sha512_1k},
    {"equal_32", bench_equal_32},
};

const testing_bench_suite hmac_benchmarks = {"hmac", benchmarks, so_countof(benchmarks)};
