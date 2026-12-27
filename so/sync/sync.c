#if __STDC_HOSTED__

#include "so/sync/sync.h"
#include "so/sync/sys.h"

#include <stdatomic.h>

// --- Mutex ---

void sync_mutex_init(sync_mutex* m) {
    so_assert(m != NULL, "sync: nil mutex");
    sync__mutex_init(m);
}

void sync_mutex_lock(sync_mutex* m) {
    so_assert(m != NULL, "sync: nil mutex");
    sync__mutex_lock(m);
}

bool sync_mutex_try_lock(sync_mutex* m) {
    so_assert(m != NULL, "sync: nil mutex");
    return sync__mutex_try_lock(m);
}

void sync_mutex_unlock(sync_mutex* m) {
    so_assert(m != NULL, "sync: nil mutex");
    sync__mutex_unlock(m);
}

void sync_mutex_free(sync_mutex* m) {
    so_assert(m != NULL, "sync: nil mutex");
    sync__mutex_free(m);
}

// --- Cond ---

void sync_cond_init(sync_cond* c, sync_mutex* mu) {
    so_assert(c != NULL, "sync: nil cond");
    so_assert(mu != NULL, "sync: nil mutex");
    c->mu = mu;
    sync__cond_init(c);
}

void sync_cond_wait(sync_cond* c) {
    so_assert(c != NULL, "sync: nil cond");
    so_assert(c->mu != NULL, "sync: uninitialized cond");
    sync__cond_wait(c);
}

bool sync_cond_wait_for(sync_cond* c, time_duration d) {
    so_assert(c != NULL, "sync: nil cond");
    so_assert(c->mu != NULL, "sync: uninitialized cond");
    if (d <= 0) {
        return false;
    }
    return sync__cond_wait_for(c, d);
}

void sync_cond_signal(sync_cond* c) {
    so_assert(c != NULL, "sync: nil cond");
    sync__cond_signal(c);
}

void sync_cond_broadcast(sync_cond* c) {
    so_assert(c != NULL, "sync: nil cond");
    sync__cond_broadcast(c);
}

void sync_cond_free(sync_cond* c) {
    so_assert(c != NULL, "sync: nil cond");
    sync__cond_free(c);
    c->mu = NULL;
}

// --- Once ---

enum {
    once_uninit = 0,
    once_running = 1,
    once_done = 2,
};

void sync_once_do(sync_once* o, void (*fn)(void*), void* arg) {
    so_assert(o != NULL, "sync: nil once");
    so_assert(fn != NULL, "sync: nil once func");
    if (atomic_load_explicit(&o->state, memory_order_acquire) == once_done) {
        return;
    }

    sync__once_lock();
    uint32_t st = atomic_load_explicit(&o->state, memory_order_relaxed);
    if (st == once_uninit) {
        atomic_store_explicit(&o->state, once_running, memory_order_relaxed);
        sync__once_unlock();

        fn(arg);

        sync__once_lock();
        atomic_store_explicit(&o->state, once_done, memory_order_release);
        sync__once_broadcast();
        sync__once_unlock();
        return;
    }
    while (atomic_load_explicit(&o->state, memory_order_acquire) != once_done) {
        sync__once_wait();
    }
    sync__once_unlock();
}

#endif  // __STDC_HOSTED__
