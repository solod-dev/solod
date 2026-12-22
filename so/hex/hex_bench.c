#include "so/hex/hex.h"
#include "so/testing/benchmark.h"

enum { buf_size = 4 << 10 };

static so_byte raw_buf[buf_size];
static so_byte hex_buf[buf_size];
static so_byte dst_buf[buf_size * 2];

static so_bytes make_raw(void) {
    static const so_byte pat[8] = {2, 3, 5, 7, 9, 11, 13, 17};
    for (so_int i = 0; i < buf_size; i++) {
        raw_buf[i] = pat[i & 7];
    }
    return so_make_slice(so_bytes, raw_buf);
}

static so_bytes make_hex(void) {
    static const so_byte pat[8] = {'2', 'b', '7', '4', '4', 'f', 'a', 'a'};
    for (so_int i = 0; i < buf_size; i++) {
        hex_buf[i] = pat[i & 7];
    }
    return so_make_slice(so_bytes, hex_buf);
}

static void bench_encode(testing_b* b) {
    so_bytes src = make_raw();
    so_bytes dst = so_make_slice(so_bytes, dst_buf);
    testing_b_set_bytes(b, src.len);
    while (testing_b_loop(b)) {
        hex_encode(dst, src);
        testing_keep(&dst_buf[0]);
    }
}

static void bench_decode(testing_b* b) {
    so_bytes src = make_hex();
    so_bytes dst = {dst_buf, 0, hex_decoded_len(src.len)};
    if (hex_decode(dst, src, NULL) != NULL) so_panic("hex_bench: bad input");
    testing_b_set_bytes(b, src.len);
    while (testing_b_loop(b)) {
        hex_decode(dst, src, NULL);
        testing_keep(&dst_buf[0]);
    }
}

static void bench_encode_to_string(testing_b* b) {
    mem_allocator* a = testing_b_allocator(b);
    so_bytes src = make_raw();
    testing_b_set_bytes(b, src.len);
    while (testing_b_loop(b)) {
        so_string s = hex_encode_to_string(a, src);
        testing_keep(&s);
        mem_delete_string(a, s);
    }
}

static void bench_decode_string(testing_b* b) {
    mem_allocator* a = testing_b_allocator(b);
    so_string src = so_bytes_string(make_hex());
    so_bytes out;
    if (hex_decode_string(&mem_system, src, &out) != NULL) so_panic("hex_bench: bad input");
    mem_delete_slice(&mem_system, out);
    testing_b_set_bytes(b, src.len);
    while (testing_b_loop(b)) {
        hex_decode_string(a, src, &out);
        testing_keep(&out);
        mem_delete_slice(a, out);
    }
}

static const testing_benchmark benchmarks[] = {
    {"encode", bench_encode},
    {"decode", bench_decode},
    {"encode_to_string", bench_encode_to_string},
    {"decode_string", bench_decode_string},
};

const testing_bench_suite hex_benchmarks = {"hex", benchmarks, so_countof(benchmarks)};
