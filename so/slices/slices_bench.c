#include "so/slices/slices.h"
#include "so/testing/benchmark.h"

so_define_slice(i64s, int64_t);

static volatile so_int sink_int;
enum { n_elems = 1024 };

static uint64_t next_u64(uint64_t* state) {
    uint64_t x = *state;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    *state = x;
    return x;
}

static void fill_ints(int64_t* dst, so_int n) {
    uint64_t rng = 0x123456789abcdef0ULL;
    for (so_int i = 0; i < n; i++) {
        dst[i] = (int64_t)next_u64(&rng);
    }
}

static void bench_sort_ints(testing_b* b) {
    static int64_t orig[n_elems];
    static int64_t work[n_elems];
    fill_ints(orig, n_elems);
    i64s s = so_make_slice(i64s, work);
    while (testing_b_loop(b)) {
        testing_b_stop_timer(b);
        memcpy(work, orig, sizeof(work));
        testing_b_start_timer(b);
        slices_sort(s);
        testing_keep(&work[0]);
    }
}

static void bench_sort_sorted(testing_b* b) {
    static int64_t work[n_elems];
    for (so_int i = 0; i < n_elems; i++) work[i] = i;
    i64s s = so_make_slice(i64s, work);
    while (testing_b_loop(b)) {
        testing_keep(&work[0]);
        slices_sort(s);
        testing_keep(&work[0]);
    }
}

static void bench_sort_strings(testing_b* b) {
    static so_byte text[n_elems][16];
    static so_string orig[n_elems];
    static so_string work[n_elems];
    uint64_t rng = 0x123456789abcdef0ULL;
    for (so_int i = 0; i < n_elems; i++) {
        memcpy(text[i], "key_", 4);
        uint64_t v = next_u64(&rng);
        for (so_int j = 4; j < 16; j++) {
            text[i][j] = (so_byte)('a' + (v % 26));
            v /= 26;
            if (v == 0) v = next_u64(&rng);
        }
        orig[i] = (so_string){text[i], 16};
    }
    so_strings s = so_make_slice(so_strings, work);
    while (testing_b_loop(b)) {
        testing_b_stop_timer(b);
        memcpy(work, orig, sizeof(work));
        testing_b_start_timer(b);
        slices_sort(s);
        testing_keep(&work[0]);
    }
}

static void bench_sort_stable(testing_b* b) {
    static int64_t orig[n_elems];
    static int64_t work[n_elems];
    fill_ints(orig, n_elems);
    i64s s = so_make_slice(i64s, work);
    while (testing_b_loop(b)) {
        testing_b_stop_timer(b);
        memcpy(work, orig, sizeof(work));
        testing_b_start_timer(b);
        slices_sort_stable_func(s, cmp_func_for(int64_t));
        testing_keep(&work[0]);
    }
}

static void bench_index(testing_b* b) {
    static int64_t work[n_elems];
    for (so_int i = 0; i < n_elems; i++) work[i] = i;
    i64s s = so_make_slice(i64s, work);
    int64_t target = -1;
    while (testing_b_loop(b)) {
        testing_keep(&target);
        sink_int = slices_index(s, target);
    }
}

static void bench_append(testing_b* b) {
    mem_allocator* a = testing_b_allocator(b);
    while (testing_b_loop(b)) {
        i64s s = {0};
        for (int64_t i = 0; i < n_elems; i++) {
            s = slices_append(a, s, i);
        }
        sink_int = s.len;
        testing_keep(&s.data[0]);
        mem_delete_slice(a, s);
    }
}

static const testing_benchmark benchmarks[] = {
    {"sort_ints", bench_sort_ints},
    {"sort_sorted", bench_sort_sorted},
    {"sort_strings", bench_sort_strings},
    {"sort_stable", bench_sort_stable},
    {"index", bench_index},
    {"append", bench_append},
};

const testing_bench_suite slices_benchmarks = {"slices", benchmarks, so_countof(benchmarks)};
