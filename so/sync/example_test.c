#if __STDC_HOSTED__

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

static const testing_test tests[] = {
    {"mutex", example_mutex},
    {"cond", example_cond},
    {"once", example_once},
};

const testing_suite sync_examples = {"sync_examples", tests, so_countof(tests)};

#endif  // __STDC_HOSTED__
