#include "so/path/path.h"
#include "so/testing/benchmark.h"

static volatile so_string sink;

#define sample_path "/usr/local/share/doc/solod/design.md"
#define dirty_path "/a/b/../c/./d//e/../../f/g"

static void clean(testing_b* b, so_string p) {
    so_byte buf[64];
    so_bytes dst = so_make_slice(so_bytes, buf);
    while (testing_b_loop(b)) {
        testing_keep(&p);
        sink = path_clean(dst, p);
    }
}

static void bench_clean(testing_b* b) { clean(b, so_str(sample_path)); }
static void bench_clean_dirty(testing_b* b) { clean(b, so_str(dirty_path)); }

static void bench_join(testing_b* b) {
    mem_allocator* a = testing_b_allocator(b);
    so_string parts[] = {so_str("one"), so_str("two"), so_str("three"), so_str("four")};
    so_strings elems = so_make_slice(so_strings, parts);
    while (testing_b_loop(b)) {
        testing_keep(&elems);
        so_string s = path_join(a, elems);
        testing_keep(&s);
        mem_delete_string(a, s);
    }
}

static void bench_base(testing_b* b) {
    so_string p = so_str(sample_path);
    while (testing_b_loop(b)) {
        testing_keep(&p);
        sink = path_base(p);
    }
}

static void bench_ext(testing_b* b) {
    so_string p = so_str(sample_path);
    while (testing_b_loop(b)) {
        testing_keep(&p);
        sink = path_ext(p);
    }
}

static const testing_benchmark benchmarks[] = {
    {"clean", bench_clean},
    {"clean_dirty", bench_clean_dirty},
    {"join", bench_join},
    {"base", bench_base},
    {"ext", bench_ext},
};

const testing_bench_suite path_benchmarks = {"path", benchmarks, so_countof(benchmarks)};
