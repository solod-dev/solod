#if __STDC_HOSTED__

#include "so/sync/sync.h"
#include "so/testing/testing.h"
#include "so/time/time.h"

#include <stdatomic.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#endif

// Minimal cross-platform thread helper for testing sync without depending on
// a higher-level concurrency package.
typedef struct test_thread {
    void (*fn)(void*);
    void* arg;
#ifdef _WIN32
    HANDLE handle;
#else
    pthread_t handle;
#endif
} test_thread;

#ifdef _WIN32
static DWORD WINAPI test_thread_entry(LPVOID param) {
    test_thread* th = (test_thread*)param;
    th->fn(th->arg);
    return 0;
}

static void test_thread_start(test_thread* th, void (*fn)(void*), void* arg) {
    th->fn = fn;
    th->arg = arg;
    th->handle = CreateThread(NULL, 0, test_thread_entry, th, 0, NULL);
    if (th->handle == NULL) {
        so_panic("sync_test: CreateThread failed");
    }
}

static void test_thread_join(test_thread* th) {
    if (WaitForSingleObject(th->handle, INFINITE) != WAIT_OBJECT_0) {
        so_panic("sync_test: WaitForSingleObject failed");
    }
    CloseHandle(th->handle);
}
#else
static void* test_thread_entry(void* param) {
    test_thread* th = (test_thread*)param;
    th->fn(th->arg);
    return NULL;
}

static void test_thread_start(test_thread* th, void (*fn)(void*), void* arg) {
    th->fn = fn;
    th->arg = arg;
    if (pthread_create(&th->handle, NULL, test_thread_entry, th) != 0) {
        so_panic("sync_test: pthread_create failed");
    }
}

static void test_thread_join(test_thread* th) {
    if (pthread_join(th->handle, NULL) != 0) {
        so_panic("sync_test: pthread_join failed");
    }
}
#endif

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
    test_thread th;
    test_thread_start(&th, try_lock_worker, &st);
    test_thread_join(&th);
    sync_mutex_unlock(&st.mu);

    testing_want_true(t, !st.got_lock);

    // Once unlocked, another thread succeeds.
    test_thread_start(&th, try_lock_worker, &st);
    test_thread_join(&th);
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

    test_thread threads[n_threads];
    for (so_int i = 0; i < n_threads; i++) {
        test_thread_start(&threads[i], counter_worker, &st);
    }
    for (so_int i = 0; i < n_threads; i++) {
        test_thread_join(&threads[i]);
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

    test_thread th;
    test_thread_start(&th, signal_worker, &st);

    sync_mutex_lock(&st.mu);
    while (!st.ready) {
        sync_cond_wait(&st.cv);
    }
    bool ready = st.ready;
    sync_mutex_unlock(&st.mu);

    test_thread_join(&th);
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

    test_thread threads[n_threads];
    for (so_int i = 0; i < n_threads; i++) {
        test_thread_start(&threads[i], broadcast_worker, &st);
    }

    sync_mutex_lock(&st.mu);
    while (st.waiting < n_threads) {
        sync_cond_wait(&st.ready_cv);
    }
    st.go = true;
    sync_cond_broadcast(&st.go_cv);
    sync_mutex_unlock(&st.mu);

    for (so_int i = 0; i < n_threads; i++) {
        test_thread_join(&threads[i]);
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

    test_thread th;
    test_thread_start(&th, signal_worker, &st);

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

    test_thread_join(&th);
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

    test_thread threads[n_threads];
    for (so_int i = 0; i < n_threads; i++) {
        test_thread_start(&threads[i], once_race_worker, &st);
    }
    for (so_int i = 0; i < n_threads; i++) {
        test_thread_join(&threads[i]);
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
};

const testing_suite sync_tests = {"sync", tests, so_countof(tests)};

#endif  // __STDC_HOSTED__
