#include "so/testing/benchmark.h"
#include "so/utf8/utf8.h"

static volatile bool sink_bool;
static volatile so_int sink_int;
static volatile so_rune sink_rune;

enum { buf_size = 4 << 10 };

static so_byte ascii_buf[buf_size];
static so_byte utf8_buf[buf_size];

static so_string make_ascii(void) {
    for (so_int i = 0; i < buf_size; i++) {
        ascii_buf[i] = (so_byte)('a' + (i % 26));
    }
    return (so_string){ascii_buf, buf_size};
}

static so_string make_utf8(void) {
    const so_string sample = so_str("Ñ本😀");  // 2 + 3 + 4 = 9 bytes
    so_int len = 0;
    while (len + sample.len <= buf_size) {
        memcpy(utf8_buf + len, sample.data, (size_t)sample.len);
        len += sample.len;
    }
    return (so_string){utf8_buf, len};
}

static void bench_valid_ascii(testing_b* b) {
    so_string s = make_ascii();
    testing_b_set_bytes(b, s.len);
    while (testing_b_loop(b)) {
        testing_keep(&s);
        sink_bool = utf8_valid_string(s);
    }
}

static void bench_valid_utf8(testing_b* b) {
    so_string s = make_utf8();
    testing_b_set_bytes(b, s.len);
    while (testing_b_loop(b)) {
        testing_keep(&s);
        sink_bool = utf8_valid_string(s);
    }
}

static void bench_rune_count_ascii(testing_b* b) {
    so_string s = make_ascii();
    testing_b_set_bytes(b, s.len);
    while (testing_b_loop(b)) {
        testing_keep(&s);
        sink_int = utf8_rune_count_in_string(s);
    }
}

static void bench_rune_count_utf8(testing_b* b) {
    so_string s = make_utf8();
    testing_b_set_bytes(b, s.len);
    while (testing_b_loop(b)) {
        testing_keep(&s);
        sink_int = utf8_rune_count_in_string(s);
    }
}

static void bench_decode_utf8(testing_b* b) {
    so_string s = make_utf8();
    testing_b_set_bytes(b, s.len);
    while (testing_b_loop(b)) {
        so_string cur = s;
        testing_keep(&cur);
        so_rune sum = 0;
        while (cur.len > 0) {
            so_int sz;
            sum += utf8_decode_rune_in_string(cur, &sz);
            cur = so_string_slice(cur, sz, cur.len);
        }
        sink_rune = sum;
    }
}

static void bench_encode_utf8(testing_b* b) {
    so_string s = make_utf8();
    static so_rune runes[buf_size];
    so_int nrunes = 0;
    for (so_string cur = s; cur.len > 0;) {
        so_int sz;
        runes[nrunes++] = utf8_decode_rune_in_string(cur, &sz);
        cur = so_string_slice(cur, sz, cur.len);
    }
    static so_byte out[buf_size];
    testing_b_set_bytes(b, s.len);
    while (testing_b_loop(b)) {
        so_int off = 0;
        for (so_int i = 0; i < nrunes; i++) {
            off += utf8_encode_rune((so_bytes){out + off, buf_size - off, buf_size - off}, runes[i]);
        }
        sink_int = off;
        testing_keep(&out[0]);
    }
}

static const testing_benchmark benchmarks[] = {
    {"valid_ascii", bench_valid_ascii},
    {"valid_utf8", bench_valid_utf8},
    {"rune_count_ascii", bench_rune_count_ascii},
    {"rune_count_utf8", bench_rune_count_utf8},
    {"decode_utf8", bench_decode_utf8},
    {"encode_utf8", bench_encode_utf8},
};

const testing_bench_suite utf8_benchmarks = {"utf8", benchmarks, so_countof(benchmarks)};
