#include "so/bytes/bytes.h"
#include "so/testing/benchmark.h"
#include "so/utf8/utf8.h"

static void bench_write_byte(testing_b* b) {
    enum { n = 4 << 10 };
    testing_b_set_bytes(b, n);
    bytes_buffer buf = bytes_new_buffer(testing_b_allocator(b));
    bytes_buffer_grow(&buf, n);
    while (testing_b_loop(b)) {
        bytes_buffer_reset(&buf);
        for (so_int i = 0; i < n; i++) {
            bytes_buffer_write_byte(&buf, 'x');
        }
    }
    bytes_buffer_free(&buf);
}

static void bench_write_rune(testing_b* b) {
    enum { n = 4 << 10 };
    const so_rune r = 0x263A;  // '☺'
    testing_b_set_bytes(b, n * utf8_rune_len(r));
    bytes_buffer buf = bytes_new_buffer(testing_b_allocator(b));
    bytes_buffer_grow(&buf, n * utf8_utf_max);
    while (testing_b_loop(b)) {
        bytes_buffer_reset(&buf);
        for (so_int i = 0; i < n; i++) {
            bytes_buffer_write_rune(&buf, r);
        }
    }
    bytes_buffer_free(&buf);
}

static void bench_write_block(testing_b* b) {
    enum { n = 2 << 16 };
    static so_byte block[1024];
    mem_allocator* a = testing_b_allocator(b);
    while (testing_b_loop(b)) {
        bytes_buffer buf = bytes_new_buffer(a);
        while (bytes_buffer_len(&buf) < n) {
            bytes_buffer_write(&buf, so_make_slice(so_bytes, block));
        }
        bytes_buffer_free(&buf);
    }
}

static const testing_benchmark benchmarks[] = {
    {"write_byte", bench_write_byte},
    {"write_rune", bench_write_rune},
    {"write_block", bench_write_block},
};

const testing_bench_suite bytes_benchmarks = {"bytes", benchmarks, so_countof(benchmarks)};
