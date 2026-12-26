#include "so/mem/mem.h"
#include "so/testing/benchmark.h"

enum {
    alloc_size = 64,
    alloc_align = 8,
    batch_count = 64,  // 64 * 64 = 4 KiB
    arena_size = 8 << 10,
};

static void bench_system_alloc(testing_b* b) {
    mem_allocator* a = &mem_system;
    testing_keep(&a);
    while (testing_b_loop(b)) {
        void* p = mem_alloc(a, alloc_size, alloc_align);
        testing_keep(&p);
        mem_free(a, p, alloc_size, alloc_align);
    }
}

static void bench_arena_alloc(testing_b* b) {
    static _Alignas(16) so_byte buf[arena_size];
    mem_arena arena = mem_new_arena(so_make_slice(so_bytes, buf));
    mem_allocator alloc = mem_arena_as_allocator(&arena);
    mem_allocator* a = &alloc;
    testing_keep(&a);
    while (testing_b_loop(b)) {
        void* p = mem_alloc(a, alloc_size, alloc_align);
        testing_keep(&p);
        mem_free(a, p, alloc_size, alloc_align);
    }
}

static void bench_tracker_alloc(testing_b* b) {
    static _Alignas(16) so_byte buf[arena_size];
    mem_arena arena = mem_new_arena(so_make_slice(so_bytes, buf));
    mem_allocator inner = mem_arena_as_allocator(&arena);
    mem_tracker tracker = mem_new_tracker(&inner);
    mem_allocator alloc = mem_tracker_as_allocator(&tracker);
    mem_allocator* a = &alloc;
    testing_keep(&a);
    while (testing_b_loop(b)) {
        void* p = mem_alloc(a, alloc_size, alloc_align);
        testing_keep(&p);
        mem_free(a, p, alloc_size, alloc_align);
    }
}

static void bench_arena_batch(testing_b* b) {
    static _Alignas(16) so_byte buf[arena_size];
    mem_arena arena = mem_new_arena(so_make_slice(so_bytes, buf));
    mem_allocator alloc = mem_arena_as_allocator(&arena);
    mem_allocator* a = &alloc;
    testing_keep(&a);
    while (testing_b_loop(b)) {
        for (so_int i = 0; i < batch_count; i++) {
            void* p = mem_alloc(a, alloc_size, alloc_align);
            testing_keep(&p);
        }
        mem_arena_reset(&arena);
    }
}

static void bench_system_grow(testing_b* b) {
    mem_allocator* a = &mem_system;
    testing_keep(&a);
    while (testing_b_loop(b)) {
        so_bytes s = {0};
        for (so_int i = 0; i < batch_count; i++) {
            s = mem_grow_slice(a, s, alloc_size);
            s.len += alloc_size;
        }
        testing_keep(&s.data);
        mem_delete_slice(a, s);
    }
}

static void bench_arena_grow(testing_b* b) {
    static _Alignas(16) so_byte buf[arena_size];
    mem_arena arena = mem_new_arena(so_make_slice(so_bytes, buf));
    mem_allocator alloc = mem_arena_as_allocator(&arena);
    mem_allocator* a = &alloc;
    testing_keep(&a);
    while (testing_b_loop(b)) {
        so_bytes s = {0};
        for (so_int i = 0; i < batch_count; i++) {
            s = mem_grow_slice(a, s, alloc_size);
            s.len += alloc_size;
        }
        testing_keep(&s.data);
        mem_arena_reset(&arena);
    }
}

static const testing_benchmark benchmarks[] = {
    {"system_alloc", bench_system_alloc},
    {"arena_alloc", bench_arena_alloc},
    {"tracker_alloc", bench_tracker_alloc},
    {"arena_batch", bench_arena_batch},
    {"system_grow", bench_system_grow},
    {"arena_grow", bench_arena_grow},
};

const testing_bench_suite mem_benchmarks = {"mem", benchmarks, so_countof(benchmarks)};
