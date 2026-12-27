#if __STDC_HOSTED__

#include "so/sync/sync.h"
#include "so/testing/benchmark.h"

static volatile bool sink_bool;

static void bench_mutex(testing_b* b) {
    sync_mutex mu;
    sync_mutex_init(&mu);
    while (testing_b_loop(b)) {
        sync_mutex_lock(&mu);
        sync_mutex_unlock(&mu);
    }
    sync_mutex_free(&mu);
}

static void bench_mutex_try_lock(testing_b* b) {
    sync_mutex mu;
    sync_mutex_init(&mu);
    while (testing_b_loop(b)) {
        bool ok = sync_mutex_try_lock(&mu);
        sink_bool = ok;
        if (ok) {
            sync_mutex_unlock(&mu);
        }
    }
    sync_mutex_free(&mu);
}

static void bench_cond_signal(testing_b* b) {
    sync_mutex mu;
    sync_cond cv;
    sync_mutex_init(&mu);
    sync_cond_init(&cv, &mu);
    while (testing_b_loop(b)) {
        sync_cond_signal(&cv);
    }
    sync_cond_free(&cv);
    sync_mutex_free(&mu);
}

static void noop_fn(void* arg) {
    (void)arg;
}

static void bench_once_done(testing_b* b) {
    sync_once once = {0};
    sync_once_do(&once, noop_fn, NULL);
    while (testing_b_loop(b)) {
        testing_keep(&once);
        sync_once_do(&once, noop_fn, NULL);
    }
}

static const testing_benchmark benchmarks[] = {
    {"mutex", bench_mutex},
    {"mutex_try_lock", bench_mutex_try_lock},
    {"cond_signal", bench_cond_signal},
    {"once_done", bench_once_done},
};

const testing_bench_suite sync_benchmarks = {"sync", benchmarks, so_countof(benchmarks)};

#endif  // __STDC_HOSTED__
