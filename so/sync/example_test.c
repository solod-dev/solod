#if __STDC_HOSTED__

#include <stdatomic.h>

#include "so/sync/sync.h"
#include "so/testing/testing.h"

static void example_mutex(testing_t* t) {
    // Initialize a mutex before use and free it when done.
    sync_mutex mu;
    sync_mutex_init(&mu);

    so_int count = 0;
    sync_mutex_lock(&mu);
    count++;
    sync_mutex_unlock(&mu);

    if (sync_mutex_try_lock(&mu)) {
        count++;
        sync_mutex_unlock(&mu);
    }

    sync_mutex_free(&mu);
    testing_want_equal(t, count, 2);
}

static void example_cond(testing_t* t) {
    // A condition variable is bound to its mutex at init.
    sync_mutex mu;
    sync_cond cv;
    sync_mutex_init(&mu);
    sync_cond_init(&cv, &mu);

    // Waiting with a short timeout returns false when not signaled.
    sync_mutex_lock(&mu);
    bool signaled = sync_cond_wait_for(&cv, time_millisecond);
    sync_mutex_unlock(&mu);
    testing_want_true(t, !signaled);

    sync_cond_free(&cv);
    sync_mutex_free(&mu);
}

static void init_answer(void* arg) {
    so_int* answer = (so_int*)arg;
    *answer = 42;
}

static void example_once(testing_t* t) {
    // Zero-initialized sync_once needs no init or free.
    sync_once once = {0};
    so_int answer = 0;

    for (so_int i = 0; i < 3; i++) {
        sync_once_do(&once, init_answer, &answer);
    }

    testing_want_equal(t, answer, 42);
}

typedef struct double_job {
    so_int in;
    so_int out;
} double_job;

static void double_worker(void* arg) {
    double_job* job = (double_job*)arg;
    job->out = job->in * 2;
}

static void example_thread(testing_t* t) {
    // Pass inputs and collect results through the argument struct.
    double_job job = {.in = 21};
    sync_thread th = sync_thread_start(double_worker, &job);
    sync_thread_join(th);
    testing_want_equal(t, job.out, 42);
}

typedef struct fan_out_state {
    sync_wait_group wg;
    _Atomic so_int total;
} fan_out_state;

static void fan_out_worker(void* arg) {
    fan_out_state* st = (fan_out_state*)arg;
    atomic_fetch_add(&st->total, 1);
    sync_wait_group_done(&st->wg);
}

static void example_wait_group(testing_t* t) {
    // Zero-initialized sync_wait_group needs no init or free.
    fan_out_state st = {0};

    enum { n_workers = 4 };
    sync_wait_group_add(&st.wg, n_workers);
    for (so_int i = 0; i < n_workers; i++) {
        sync_thread_detach(sync_thread_start(fan_out_worker, &st));
    }

    sync_wait_group_wait(&st.wg);
    testing_want_equal(t, atomic_load(&st.total), n_workers);
}

sync_define_chan(example_int_chan, so_int);

typedef struct pool_server {
    example_int_chan in;
    _Atomic so_int total;
} pool_server;

static void pool_worker(void* arg) {
    pool_server* srv = (pool_server*)arg;
    so_int v = 0;
    while (sync_chan_recv(&srv->in, &v)) {
        atomic_fetch_add(&srv->total, v);
    }
}

static void example_chan(testing_t* t) {
    // Use a fixed-size buffered channel to bound concurrency across workers.
    enum { n_workers = 4,
           q_len = 8 };
    so_int buf[n_workers + q_len];
    pool_server srv = {0};
    sync_chan_init(&srv.in, buf, so_countof(buf));

    // Start the workers.
    sync_thread workers[n_workers];
    for (so_int i = 0; i < n_workers; i++) {
        workers[i] = sync_thread_start(pool_worker, &srv);
    }

    // Process 100 units of work.
    for (so_int i = 0; i < 100; i++) {
        sync_chan_send(&srv.in, i);
    }
    sync_chan_close(&srv.in);

    // Wait for the workers to finish.
    for (so_int i = 0; i < n_workers; i++) {
        sync_thread_join(workers[i]);
    }
    sync_chan_free(&srv.in);

    testing_want_equal(t, atomic_load(&srv.total), 4950);
}

static const testing_test tests[] = {
    {"mutex", example_mutex},
    {"cond", example_cond},
    {"once", example_once},
    {"thread", example_thread},
    {"wait_group", example_wait_group},
    {"chan", example_chan},
};

const testing_suite sync_examples = {"sync_examples", tests, so_countof(tests)};

#endif  // __STDC_HOSTED__
