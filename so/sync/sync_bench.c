#if __STDC_HOSTED__

#include "so/sync/sync.h"
#include "so/testing/benchmark.h"

static volatile bool sink_bool;
static volatile so_int sink_int;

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

static void bench_wait_group(testing_b* b) {
    sync_wait_group wg = {0};
    while (testing_b_loop(b)) {
        testing_keep(&wg);
        sync_wait_group_add(&wg, 1);
        sync_wait_group_done(&wg);
        sync_wait_group_wait(&wg);
    }
}

static void bench_thread(testing_b* b) {
    while (testing_b_loop(b)) {
        sync_thread th = sync_thread_start(noop_fn, NULL);
        sync_thread_join(th);
    }
}

sync_define_chan(bench_int_chan, so_int);

static void bench_chan(testing_b* b) {
    so_int buf[16];
    bench_int_chan ch;
    sync_chan_init(&ch, buf, so_countof(buf));
    so_int v = 0;
    while (testing_b_loop(b)) {
        sync_chan_send(&ch, v);
        sync_chan_recv(&ch, &v);
    }
    sink_int = v;
    sync_chan_free(&ch);
}

typedef struct ping_pong_state {
    bench_int_chan ping;
    bench_int_chan pong;
} ping_pong_state;

static void ping_pong_worker(void* arg) {
    ping_pong_state* st = (ping_pong_state*)arg;
    so_int v = 0;
    while (sync_chan_recv(&st->ping, &v)) {
        sync_chan_send(&st->pong, v);
    }
}

static void bench_chan_ping_pong(testing_b* b) {
    so_int ping_buf[1];
    so_int pong_buf[1];
    ping_pong_state st;
    sync_chan_init(&st.ping, ping_buf, so_countof(ping_buf));
    sync_chan_init(&st.pong, pong_buf, so_countof(pong_buf));
    sync_thread th = sync_thread_start(ping_pong_worker, &st);
    so_int v = 0;
    while (testing_b_loop(b)) {
        sync_chan_send(&st.ping, v);
        sync_chan_recv(&st.pong, &v);
    }
    sink_int = v;
    sync_chan_close(&st.ping);
    sync_thread_join(th);
    sync_chan_free(&st.pong);
    sync_chan_free(&st.ping);
}

static const testing_benchmark benchmarks[] = {
    {"mutex", bench_mutex},
    {"mutex_try_lock", bench_mutex_try_lock},
    {"cond_signal", bench_cond_signal},
    {"once_done", bench_once_done},
    {"wait_group", bench_wait_group},
    {"thread", bench_thread},
    {"chan", bench_chan},
    {"chan_ping_pong", bench_chan_ping_pong},
};

const testing_bench_suite sync_benchmarks = {"sync", benchmarks, so_countof(benchmarks)};

#endif  // __STDC_HOSTED__
