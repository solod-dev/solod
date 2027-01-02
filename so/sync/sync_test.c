#if __STDC_HOSTED__

#include <stdatomic.h>

#include "so/sync/sync.h"
#include "so/testing/testing.h"
#include "so/time/time.h"

// --- Mutex ---

static void test_mutex_basic(testing_t* t) {
    sync_mutex mu;
    sync_mutex_init(&mu);

    sync_mutex_lock(&mu);
    sync_mutex_unlock(&mu);

    testing_want_true(t, sync_mutex_try_lock(&mu));
    sync_mutex_unlock(&mu);

    sync_mutex_free(&mu);
}

typedef struct try_lock_state {
    sync_mutex mu;
    bool got_lock;
} try_lock_state;

static void try_lock_worker(void* arg) {
    try_lock_state* st = (try_lock_state*)arg;
    st->got_lock = sync_mutex_try_lock(&st->mu);
    if (st->got_lock) {
        sync_mutex_unlock(&st->mu);
    }
}

static void test_mutex_try_lock_contended(testing_t* t) {
    try_lock_state st;
    sync_mutex_init(&st.mu);
    st.got_lock = true;

    sync_mutex_lock(&st.mu);
    sync_thread th = sync_thread_start(try_lock_worker, &st);
    sync_thread_join(th);
    sync_mutex_unlock(&st.mu);

    testing_want_true(t, !st.got_lock);

    // Once unlocked, another thread succeeds.
    th = sync_thread_start(try_lock_worker, &st);
    sync_thread_join(th);
    testing_want_true(t, st.got_lock);

    sync_mutex_free(&st.mu);
}

typedef struct counter_state {
    sync_mutex mu;
    so_int count;
    so_int iters;
} counter_state;

static void counter_worker(void* arg) {
    counter_state* st = (counter_state*)arg;
    for (so_int i = 0; i < st->iters; i++) {
        sync_mutex_lock(&st->mu);
        st->count++;
        sync_mutex_unlock(&st->mu);
    }
}

static void test_mutex_contention(testing_t* t) {
    enum { n_threads = 4,
           iters = 10000 };
    counter_state st = {.count = 0, .iters = iters};
    sync_mutex_init(&st.mu);

    sync_thread threads[n_threads];
    for (so_int i = 0; i < n_threads; i++) {
        threads[i] = sync_thread_start(counter_worker, &st);
    }
    for (so_int i = 0; i < n_threads; i++) {
        sync_thread_join(threads[i]);
    }

    testing_want_equal(t, st.count, n_threads * iters);
    sync_mutex_free(&st.mu);
}

// --- Cond ---

typedef struct signal_state {
    sync_mutex mu;
    sync_cond cv;
    bool ready;
} signal_state;

static void signal_worker(void* arg) {
    signal_state* st = (signal_state*)arg;
    time_sleep(10 * time_millisecond);
    sync_mutex_lock(&st->mu);
    st->ready = true;
    sync_cond_signal(&st->cv);
    sync_mutex_unlock(&st->mu);
}

static void test_cond_signal(testing_t* t) {
    signal_state st = {.ready = false};
    sync_mutex_init(&st.mu);
    sync_cond_init(&st.cv, &st.mu);

    sync_thread th = sync_thread_start(signal_worker, &st);

    sync_mutex_lock(&st.mu);
    while (!st.ready) {
        sync_cond_wait(&st.cv);
    }
    bool ready = st.ready;
    sync_mutex_unlock(&st.mu);

    sync_thread_join(th);
    testing_want_true(t, ready);

    sync_cond_free(&st.cv);
    sync_mutex_free(&st.mu);
}

typedef struct broadcast_state {
    sync_mutex mu;
    sync_cond ready_cv;
    sync_cond go_cv;
    bool go;
    so_int waiting;
    so_int woken;
} broadcast_state;

static void broadcast_worker(void* arg) {
    broadcast_state* st = (broadcast_state*)arg;
    sync_mutex_lock(&st->mu);
    st->waiting++;
    sync_cond_signal(&st->ready_cv);
    while (!st->go) {
        sync_cond_wait(&st->go_cv);
    }
    st->woken++;
    sync_mutex_unlock(&st->mu);
}

static void test_cond_broadcast(testing_t* t) {
    enum { n_threads = 4 };
    broadcast_state st = {.go = false, .waiting = 0, .woken = 0};
    sync_mutex_init(&st.mu);
    sync_cond_init(&st.ready_cv, &st.mu);
    sync_cond_init(&st.go_cv, &st.mu);

    sync_thread threads[n_threads];
    for (so_int i = 0; i < n_threads; i++) {
        threads[i] = sync_thread_start(broadcast_worker, &st);
    }

    sync_mutex_lock(&st.mu);
    while (st.waiting < n_threads) {
        sync_cond_wait(&st.ready_cv);
    }
    st.go = true;
    sync_cond_broadcast(&st.go_cv);
    sync_mutex_unlock(&st.mu);

    for (so_int i = 0; i < n_threads; i++) {
        sync_thread_join(threads[i]);
    }

    testing_want_equal(t, st.woken, n_threads);
    sync_cond_free(&st.go_cv);
    sync_cond_free(&st.ready_cv);
    sync_mutex_free(&st.mu);
}

static void test_cond_wait_for_timeout(testing_t* t) {
    sync_mutex mu;
    sync_cond cv;
    sync_mutex_init(&mu);
    sync_cond_init(&cv, &mu);

    sync_mutex_lock(&mu);

    // Non-positive durations return false immediately without blocking.
    testing_want_true(t, !sync_cond_wait_for(&cv, 0));
    testing_want_true(t, !sync_cond_wait_for(&cv, -10 * time_millisecond));

    // Positive duration times out and returns false.
    time_time start = time_now();
    bool signaled = sync_cond_wait_for(&cv, 20 * time_millisecond);
    time_duration elapsed = time_since(start);
    sync_mutex_unlock(&mu);

    testing_want_true(t, !signaled);
    testing_want_true(t, elapsed >= 10 * time_millisecond);

    sync_cond_free(&cv);
    sync_mutex_free(&mu);
}

static void test_cond_wait_for_signaled(testing_t* t) {
    signal_state st = {.ready = false};
    sync_mutex_init(&st.mu);
    sync_cond_init(&st.cv, &st.mu);

    sync_thread th = sync_thread_start(signal_worker, &st);

    time_time start = time_now();
    sync_mutex_lock(&st.mu);
    bool signaled = true;
    while (!st.ready) {
        signaled = sync_cond_wait_for(&st.cv, 2 * time_second);
        if (!signaled) {
            break;
        }
    }
    bool ready = st.ready;
    sync_mutex_unlock(&st.mu);
    time_duration elapsed = time_since(start);

    sync_thread_join(th);
    testing_want_true(t, signaled);
    testing_want_true(t, ready);
    testing_want_true(t, elapsed < time_second);

    sync_cond_free(&st.cv);
    sync_mutex_free(&st.mu);
}

// --- Once ---

static void inc_int(void* arg) {
    so_int* n = (so_int*)arg;
    (*n)++;
}

static void test_once_basic(testing_t* t) {
    sync_once once = {0};
    so_int calls = 0;

    sync_once_do(&once, inc_int, &calls);
    sync_once_do(&once, inc_int, &calls);
    sync_once_do(&once, inc_int, &calls);

    testing_want_equal(t, calls, 1);
}

static sync_once file_scope_once = {0};
static so_int file_scope_val = 0;

static void init_file_scope(void* arg) {
    (void)arg;
    file_scope_val += 42;
}

static void test_once_static(testing_t* t) {
    sync_once_do(&file_scope_once, init_file_scope, NULL);
    sync_once_do(&file_scope_once, init_file_scope, NULL);
    testing_want_equal(t, file_scope_val, 42);
}

typedef struct once_race_state {
    sync_once once;
    _Atomic so_int calls;
    so_int value;
    _Atomic so_int saw_value;
} once_race_state;

static void slow_init(void* arg) {
    once_race_state* st = (once_race_state*)arg;
    atomic_fetch_add(&st->calls, 1);
    time_sleep(15 * time_millisecond);
    st->value = 12345;
}

static void once_race_worker(void* arg) {
    once_race_state* st = (once_race_state*)arg;
    sync_once_do(&st->once, slow_init, st);
    if (st->value == 12345) {
        atomic_fetch_add(&st->saw_value, 1);
    }
}

static void test_once_concurrent(testing_t* t) {
    enum { n_threads = 8 };
    once_race_state st = {0};

    sync_thread threads[n_threads];
    for (so_int i = 0; i < n_threads; i++) {
        threads[i] = sync_thread_start(once_race_worker, &st);
    }
    for (so_int i = 0; i < n_threads; i++) {
        sync_thread_join(threads[i]);
    }

    testing_want_equal(t, atomic_load(&st.calls), 1);
    testing_want_equal(t, atomic_load(&st.saw_value), n_threads);
}

typedef struct nested_once_state {
    sync_once outer;
    sync_once inner;
    so_int order;
} nested_once_state;

static void nested_inner_fn(void* arg) {
    nested_once_state* st = (nested_once_state*)arg;
    st->order = st->order * 10 + 2;
}

static void nested_outer_fn(void* arg) {
    nested_once_state* st = (nested_once_state*)arg;
    st->order = st->order * 10 + 1;
    sync_once_do(&st->inner, nested_inner_fn, st);
    st->order = st->order * 10 + 3;
}

static void test_once_nested(testing_t* t) {
    nested_once_state st = {0};
    sync_once_do(&st.outer, nested_outer_fn, &st);
    sync_once_do(&st.inner, nested_inner_fn, &st);
    testing_want_equal(t, st.order, 123);
}

// --- WaitGroup ---

typedef struct wg_state {
    sync_wait_group wg;
    _Atomic so_int completed;
} wg_state;

static void wg_worker(void* arg) {
    wg_state* st = (wg_state*)arg;
    time_sleep(5 * time_millisecond);
    atomic_fetch_add(&st->completed, 1);
    sync_wait_group_done(&st->wg);
}

static void test_wait_group_basic(testing_t* t) {
    enum { n_threads = 4 };
    wg_state st = {0};

    // Wait on zero counter returns immediately.
    sync_wait_group_wait(&st.wg);

    sync_wait_group_add(&st.wg, n_threads);
    sync_thread threads[n_threads];
    for (so_int i = 0; i < n_threads; i++) {
        threads[i] = sync_thread_start(wg_worker, &st);
    }

    sync_wait_group_wait(&st.wg);
    testing_want_equal(t, atomic_load(&st.completed), n_threads);

    for (so_int i = 0; i < n_threads; i++) {
        sync_thread_join(threads[i]);
    }
}

static void test_wait_group_reuse(testing_t* t) {
    enum { n_waves = 3,
           n_threads = 3 };
    wg_state st = {0};

    for (so_int w = 0; w < n_waves; w++) {
        sync_wait_group_add(&st.wg, n_threads);
        sync_thread threads[n_threads];
        for (so_int i = 0; i < n_threads; i++) {
            threads[i] = sync_thread_start(wg_worker, &st);
        }
        sync_wait_group_wait(&st.wg);
        for (so_int i = 0; i < n_threads; i++) {
            sync_thread_join(threads[i]);
        }
    }

    testing_want_equal(t, atomic_load(&st.completed), n_waves * n_threads);
}

typedef struct wg_waiters_state {
    sync_wait_group wg;
    _Atomic so_int woken;
} wg_waiters_state;

static void wg_waiter(void* arg) {
    wg_waiters_state* st = (wg_waiters_state*)arg;
    sync_wait_group_wait(&st->wg);
    atomic_fetch_add(&st->woken, 1);
}

static void test_wait_group_multiple_waiters(testing_t* t) {
    enum { n_waiters = 3 };
    wg_waiters_state st = {0};
    sync_wait_group_add(&st.wg, 1);

    sync_thread waiters[n_waiters];
    for (so_int i = 0; i < n_waiters; i++) {
        waiters[i] = sync_thread_start(wg_waiter, &st);
    }

    time_sleep(10 * time_millisecond);
    testing_want_equal(t, atomic_load(&st.woken), 0);

    sync_wait_group_done(&st.wg);
    for (so_int i = 0; i < n_waiters; i++) {
        sync_thread_join(waiters[i]);
    }
    testing_want_equal(t, atomic_load(&st.woken), n_waiters);
}

// --- Threads ---

typedef struct square_job {
    so_int in;
    so_int out;
} square_job;

static void square_worker(void* arg) {
    square_job* job = (square_job*)arg;
    job->out = job->in * job->in;
}

static void test_thread_start_join(testing_t* t) {
    square_job job = {.in = 13, .out = 0};
    sync_thread th = sync_thread_start(square_worker, &job);
    sync_thread_join(th);
    testing_want_equal(t, job.out, 169);
}

static void test_thread_detach(testing_t* t) {
    enum { n_threads = 4 };
    wg_state st = {0};
    sync_wait_group_add(&st.wg, n_threads);

    for (so_int i = 0; i < n_threads; i++) {
        sync_thread_detach(sync_thread_start(wg_worker, &st));
    }

    sync_wait_group_wait(&st.wg);
    testing_want_equal(t, atomic_load(&st.completed), n_threads);
}

static void test_num_cpu(testing_t* t) {
    testing_want_true(t, sync_num_cpu() >= 1);
}

// --- Channels ---

sync_define_chan(int_chan, so_int);

typedef struct chan_item {
    so_int id;
    so_string tag;
} chan_item;

sync_define_chan(item_chan, chan_item);

typedef struct aligned_item {
    _Alignas(32) int64_t a;
    int64_t b;
} aligned_item;

sync_define_chan(aligned_chan, aligned_item);

static void test_chan_basic(testing_t* t) {
    int_chan ch = sync_stack_chan(int_chan, 3);

    testing_want_equal(t, sync_chan_cap(&ch), 3);
    testing_want_equal(t, sync_chan_len(&ch), 0);

    // Fill, partially drain, and wrap around the ring buffer.
    sync_chan_send(&ch, 10);
    sync_chan_send(&ch, 20);
    sync_chan_send(&ch, 30);
    testing_want_equal(t, sync_chan_len(&ch), 3);

    so_int v = 0;
    testing_want_true(t, sync_chan_recv(&ch, &v));
    testing_want_equal(t, v, 10);
    testing_want_true(t, sync_chan_recv(&ch, &v));
    testing_want_equal(t, v, 20);
    testing_want_equal(t, sync_chan_len(&ch), 1);

    sync_chan_send(&ch, 40);
    sync_chan_send(&ch, 50);
    testing_want_equal(t, sync_chan_len(&ch), 3);

    testing_want_true(t, sync_chan_recv(&ch, &v));
    testing_want_equal(t, v, 30);
    testing_want_true(t, sync_chan_recv(&ch, &v));
    testing_want_equal(t, v, 40);
    testing_want_true(t, sync_chan_recv(&ch, &v));
    testing_want_equal(t, v, 50);
    testing_want_equal(t, sync_chan_len(&ch), 0);

    // Receiving with NULL out discards the value.
    sync_chan_send(&ch, 60);
    testing_want_true(t, sync_chan_recv(&ch, NULL));
    testing_want_equal(t, sync_chan_len(&ch), 0);

    sync_chan_free(&ch);
    // Double free is a no-op.
    sync_chan_free(&ch);

    // Capacity 1 and struct elements.
    item_chan ich = sync_stack_chan(item_chan, 1);
    sync_chan_send(&ich, ((chan_item){.id = 7, .tag = so_str("ok")}));
    chan_item got = {0};
    testing_want_true(t, sync_chan_recv(&ich, &got));
    testing_want_equal(t, got.id, 7);
    testing_want_equal(t, got.tag, so_str("ok"));
    sync_chan_free(&ich);
}

static int_chan make_heap_chan(mem_allocator* a, so_int cap) {
    return sync_new_chan(int_chan, a, cap);
}

static void test_chan_new(testing_t* t) {
    mem_allocator* a = testing_allocator(t);

    // Allocator-backed channel can be returned by value from a helper.
    so_int cap = 5;
    int_chan ch = make_heap_chan(a, cap);
    testing_want_equal(t, sync_chan_cap(&ch), cap);
    testing_want_equal(t, sync_chan_len(&ch), 0);

    for (so_int i = 0; i < cap; i++) {
        sync_chan_send(&ch, i * 10);
    }
    testing_want_equal(t, sync_chan_len(&ch), cap);

    // Copying the handle shares the underlying channel.
    int_chan alias = ch;
    for (so_int i = 0; i < cap; i++) {
        so_int v = -1;
        testing_want_true(t, sync_chan_recv(&alias, &v));
        testing_want_equal(t, v, i * 10);
    }
    testing_want_equal(t, sync_chan_len(&ch), 0);
    sync_chan_free(&ch);
    sync_chan_free(&ch);

    // Over-aligned element type.
    aligned_chan ach = sync_new_chan(aligned_chan, a, 2);
    testing_want_true(t, ((uintptr_t)ach.buf % _Alignof(aligned_item)) == 0);
    sync_chan_send(&ach, ((aligned_item){.a = 11, .b = 22}));
    aligned_item got = {0};
    testing_want_true(t, sync_chan_recv(&ach, &got));
    testing_want_equal(t, got.a, 11);
    testing_want_equal(t, got.b, 22);
    sync_chan_free(&ach);

    // Works with a stack arena allocator.
    mem_allocator stack_a = mem_stack_allocator(1024);
    int_chan sch = sync_new_chan(int_chan, &stack_a, 4);
    sync_chan_send(&sch, 99);
    so_int sv = 0;
    testing_want_true(t, sync_chan_recv(&sch, &sv));
    testing_want_equal(t, sv, 99);
    sync_chan_free(&sch);
}

static void test_chan_zero(testing_t* t) {
    int_chan ch = {0};
    testing_want_equal(t, sync_chan_len(&ch), 0);
    testing_want_equal(t, sync_chan_cap(&ch), 0);
    sync_chan_free(&ch);
}

static void test_chan_close_drain(testing_t* t) {
    int_chan ch = sync_stack_chan(int_chan, 4);

    sync_chan_send(&ch, 1);
    sync_chan_send(&ch, 2);
    sync_chan_send(&ch, 3);
    sync_chan_close(&ch);

    so_int v = 0;
    testing_want_true(t, sync_chan_recv(&ch, &v));
    testing_want_equal(t, v, 1);
    testing_want_true(t, sync_chan_recv(&ch, &v));
    testing_want_equal(t, v, 2);
    testing_want_true(t, sync_chan_recv(&ch, &v));
    testing_want_equal(t, v, 3);

    // Once drained, recv returns false and zeroes *out.
    v = 999;
    testing_want_true(t, !sync_chan_recv(&ch, &v));
    testing_want_equal(t, v, 0);
    testing_want_true(t, !sync_chan_recv(&ch, NULL));

    sync_chan_free(&ch);
}

typedef struct chan_spsc_state {
    int_chan ch;
    so_int count;
} chan_spsc_state;

static void chan_producer(void* arg) {
    chan_spsc_state* st = (chan_spsc_state*)arg;
    for (so_int i = 0; i < st->count; i++) {
        sync_chan_send(&st->ch, i);
    }
    sync_chan_close(&st->ch);
}

static void test_chan_blocking(testing_t* t) {
    enum { cap = 4,
           count = 200 };
    chan_spsc_state st = {
        .ch = sync_stack_chan(int_chan, cap),
        .count = count,
    };

    sync_thread prod = sync_thread_start(chan_producer, &st);

    so_int expected = 0;
    so_int v = 0;
    while (sync_chan_recv(&st.ch, &v)) {
        testing_want_equal(t, v, expected);
        expected++;
    }
    testing_want_equal(t, expected, count);

    sync_thread_join(prod);
    sync_chan_free(&st.ch);
}

typedef struct chan_mpmc_state {
    int_chan ch;
    so_int per_producer;
    _Atomic int64_t sum;
    _Atomic so_int received;
} chan_mpmc_state;

static void chan_mpmc_producer(void* arg) {
    chan_mpmc_state* st = (chan_mpmc_state*)arg;
    for (so_int i = 1; i <= st->per_producer; i++) {
        sync_chan_send(&st->ch, i);
    }
}

static void chan_mpmc_consumer(void* arg) {
    chan_mpmc_state* st = (chan_mpmc_state*)arg;
    so_int v = 0;
    while (sync_chan_recv(&st->ch, &v)) {
        atomic_fetch_add(&st->sum, (int64_t)v);
        atomic_fetch_add(&st->received, 1);
    }
}

static void test_chan_mpmc(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    enum { n_prod = 4,
           n_cons = 4,
           cap = 3,
           per_prod = 1000 };
    chan_mpmc_state st = {
        .ch = sync_new_chan(int_chan, a, cap),
        .per_producer = per_prod,
    };

    sync_thread producers[n_prod];
    sync_thread consumers[n_cons];
    for (so_int i = 0; i < n_cons; i++) {
        consumers[i] = sync_thread_start(chan_mpmc_consumer, &st);
    }
    for (so_int i = 0; i < n_prod; i++) {
        producers[i] = sync_thread_start(chan_mpmc_producer, &st);
    }

    for (so_int i = 0; i < n_prod; i++) {
        sync_thread_join(producers[i]);
    }
    sync_chan_close(&st.ch);
    for (so_int i = 0; i < n_cons; i++) {
        sync_thread_join(consumers[i]);
    }

    int64_t want_sum = (int64_t)n_prod * (int64_t)per_prod * (int64_t)(per_prod + 1) / 2;
    testing_want_equal(t, atomic_load(&st.received), n_prod * per_prod);
    testing_want_equal(t, atomic_load(&st.sum), want_sum);

    sync_chan_free(&st.ch);
}

typedef struct chan_waiters_state {
    int_chan ch;
    _Atomic so_int closed_seen;
} chan_waiters_state;

static void chan_waiter(void* arg) {
    chan_waiters_state* st = (chan_waiters_state*)arg;
    so_int v = 42;
    if (!sync_chan_recv(&st->ch, &v) && v == 0) {
        atomic_fetch_add(&st->closed_seen, 1);
    }
}

static void test_chan_close_wakes_waiters(testing_t* t) {
    enum { n_waiters = 4 };
    chan_waiters_state st = {
        .ch = sync_stack_chan(int_chan, 2),
    };

    sync_thread waiters[n_waiters];
    for (so_int i = 0; i < n_waiters; i++) {
        waiters[i] = sync_thread_start(chan_waiter, &st);
    }

    time_sleep(10 * time_millisecond);
    testing_want_equal(t, atomic_load(&st.closed_seen), 0);

    sync_chan_close(&st.ch);
    for (so_int i = 0; i < n_waiters; i++) {
        sync_thread_join(waiters[i]);
    }
    testing_want_equal(t, atomic_load(&st.closed_seen), n_waiters);

    sync_chan_free(&st.ch);
}

static void delayed_closer(void* arg) {
    int_chan* ch = (int_chan*)arg;
    time_sleep(10 * time_millisecond);
    sync_chan_close(ch);
}

static void test_chan_panics(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    int_chan zero = {0};
    so_int v = 0;

    testing_want_panic(t, sync_new_chan(int_chan, NULL, 2));
    testing_want_panic(t, sync_new_chan(int_chan, a, 0));
    testing_want_panic(t, sync_new_chan(int_chan, a, -1));
    testing_want_panic(t, sync_new_chan(int_chan, a, PTRDIFF_MAX));

    testing_want_panic(t, sync_chan_send(&zero, 1));
    testing_want_panic(t, sync_chan_recv(&zero, &v));
    testing_want_panic(t, sync_chan_close(&zero));

    int_chan ch = sync_stack_chan(int_chan, 2);
    sync_chan_close(&ch);
    testing_want_panic(t, sync_chan_send(&ch, 1));
    testing_want_panic(t, sync_chan_close(&ch));
    sync_chan_free(&ch);

    // A sender blocked on a full channel panics when another thread closes it.
    int_chan one = sync_stack_chan(int_chan, 1);
    sync_chan_send(&one, 1);
    sync_thread closer = sync_thread_start(delayed_closer, &one);
    testing_want_panic(t, sync_chan_send(&one, 2));
    sync_thread_join(closer);
    sync_chan_free(&one);
}

static const testing_test tests[] = {
    {"mutex_basic", test_mutex_basic},
    {"mutex_try_lock_contended", test_mutex_try_lock_contended},
    {"mutex_contention", test_mutex_contention},
    {"cond_signal", test_cond_signal},
    {"cond_broadcast", test_cond_broadcast},
    {"cond_wait_for_timeout", test_cond_wait_for_timeout},
    {"cond_wait_for_signaled", test_cond_wait_for_signaled},
    {"once_basic", test_once_basic},
    {"once_static", test_once_static},
    {"once_concurrent", test_once_concurrent},
    {"once_nested", test_once_nested},
    {"wait_group_basic", test_wait_group_basic},
    {"wait_group_reuse", test_wait_group_reuse},
    {"wait_group_multiple_waiters", test_wait_group_multiple_waiters},
    {"thread_start_join", test_thread_start_join},
    {"thread_detach", test_thread_detach},
    {"num_cpu", test_num_cpu},
    {"chan_basic", test_chan_basic},
    {"chan_new", test_chan_new},
    {"chan_zero", test_chan_zero},
    {"chan_close_drain", test_chan_close_drain},
    {"chan_blocking", test_chan_blocking},
    {"chan_mpmc", test_chan_mpmc},
    {"chan_close_wakes_waiters", test_chan_close_wakes_waiters},
    {"chan_panics", test_chan_panics},
};

const testing_suite sync_tests = {"sync", tests, so_countof(tests)};

#endif  // __STDC_HOSTED__
