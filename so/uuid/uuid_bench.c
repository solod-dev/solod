#include "so/testing/benchmark.h"
#include "so/uuid/uuid.h"

static volatile so_string sink_str;

static void bench_new_v4(testing_b* b) {
    while (testing_b_loop(b)) {
        uuid_uuid u = uuid_new_v4();
        testing_keep(&u);
    }
}

static void bench_new_v7(testing_b* b) {
    while (testing_b_loop(b)) {
        uuid_uuid u = uuid_new_v7();
        testing_keep(&u);
    }
}

static void bench_parse(testing_b* b) {
    so_string s = so_str("f81d4fae-7dec-11d0-a765-00a0c91e6bf6");
    while (testing_b_loop(b)) {
        testing_keep(&s);
        uuid_uuid u;
        uuid_parse(s, &u);
        testing_keep(&u);
    }
}

static void bench_string(testing_b* b) {
    uuid_uuid u = uuid_must_parse(so_str("f81d4fae-7dec-11d0-a765-00a0c91e6bf6"));
    so_byte buf[uuid_len];
    so_bytes dst = so_make_slice(so_bytes, buf);
    while (testing_b_loop(b)) {
        testing_keep(&u);
        sink_str = uuid_string(u, dst);
    }
}

static const testing_benchmark benchmarks[] = {
    {"new_v4", bench_new_v4},
    {"new_v7", bench_new_v7},
    {"parse", bench_parse},
    {"string", bench_string},
};

const testing_bench_suite uuid_benchmarks = {"uuid", benchmarks, so_countof(benchmarks)};
