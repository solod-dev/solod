#include "so/maps/maps.h"
#include "so/testing/benchmark.h"

maps_define(i64_map, int64_t, int64_t);
maps_define(str_map, so_string, int64_t);

enum { n_elems = 1024 };

static volatile int64_t sink_i64;
static volatile so_int sink_int;

static uint64_t next_u64(uint64_t* state) {
    uint64_t x = *state;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    *state = x;
    return x;
}

static void make_str_keys(so_byte text[n_elems][16], so_string keys[n_elems]) {
    uint64_t rng = UINT64_C(0x123456789abcdef0);
    for (so_int i = 0; i < n_elems; i++) {
        memcpy(text[i], "key_", 4);
        uint64_t v = next_u64(&rng);
        for (so_int j = 4; j < 16; j++) {
            text[i][j] = (so_byte)('a' + (v % 26));
            v /= 26;
            if (v == 0) v = next_u64(&rng);
        }
        keys[i] = (so_string){text[i], 16};
    }
}

static void bench_int_get(testing_b* b) {
    mem_allocator* a = testing_b_allocator(b);
    i64_map m = maps_new(i64_map, a, n_elems);
    for (int64_t i = 0; i < n_elems; i++) {
        maps_set(&m, i, i * 3);
    }
    while (testing_b_loop(b)) {
        testing_keep(&m);
        int64_t sum = 0;
        for (int64_t i = 0; i < n_elems; i++) {
            sum += maps_get(&m, i);
        }
        sink_i64 = sum;
    }
    maps_free(&m);
}

static void bench_int_miss(testing_b* b) {
    mem_allocator* a = testing_b_allocator(b);
    i64_map m = maps_new(i64_map, a, n_elems);
    for (int64_t i = 0; i < n_elems; i++) {
        maps_set(&m, i, i * 3);
    }
    while (testing_b_loop(b)) {
        testing_keep(&m);
        int64_t sum = 0;
        for (int64_t i = n_elems; i < 2 * n_elems; i++) {
            sum += maps_get(&m, i);
        }
        sink_i64 = sum;
    }
    maps_free(&m);
}

static void bench_int_set(testing_b* b) {
    mem_allocator* a = testing_b_allocator(b);
    while (testing_b_loop(b)) {
        i64_map m = maps_new(i64_map, a, 0);
        for (int64_t i = 0; i < n_elems; i++) {
            maps_set(&m, i, i);
        }
        sink_int = maps_len(&m);
        maps_free(&m);
    }
}

static void bench_str_get(testing_b* b) {
    static so_byte text[n_elems][16];
    static so_string keys[n_elems];
    make_str_keys(text, keys);

    mem_allocator* a = testing_b_allocator(b);
    str_map m = maps_new(str_map, a, n_elems);
    for (so_int i = 0; i < n_elems; i++) {
        maps_set(&m, keys[i], (int64_t)i);
    }
    while (testing_b_loop(b)) {
        testing_keep(&m);
        int64_t sum = 0;
        for (so_int i = 0; i < n_elems; i++) {
            sum += maps_get(&m, keys[i]);
        }
        sink_i64 = sum;
    }
    maps_free(&m);
}

static void bench_str_set(testing_b* b) {
    static so_byte text[n_elems][16];
    static so_string keys[n_elems];
    make_str_keys(text, keys);

    mem_allocator* a = testing_b_allocator(b);
    while (testing_b_loop(b)) {
        str_map m = maps_new(str_map, a, 0);
        for (so_int i = 0; i < n_elems; i++) {
            maps_set(&m, keys[i], (int64_t)i);
        }
        sink_int = maps_len(&m);
        maps_free(&m);
    }
}

static void bench_iter(testing_b* b) {
    mem_allocator* a = testing_b_allocator(b);
    i64_map m = maps_new(i64_map, a, n_elems);
    for (int64_t i = 0; i < n_elems; i++) {
        maps_set(&m, i, i * 3);
    }
    while (testing_b_loop(b)) {
        testing_keep(&m);
        int64_t sum = 0;
        maps_iter it = maps_range(&m);
        while (maps_iter_next(&it)) {
            sum += maps_iter_key(&m, &it) + maps_iter_val(&m, &it);
        }
        sink_i64 = sum;
    }
    maps_free(&m);
}

static const testing_benchmark benchmarks[] = {
    {"int_get", bench_int_get},
    {"int_miss", bench_int_miss},
    {"int_set", bench_int_set},
    {"str_get", bench_str_get},
    {"str_set", bench_str_set},
    {"iter", bench_iter},
};

const testing_bench_suite maps_benchmarks = {"maps", benchmarks, so_countof(benchmarks)};
