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

// --- WaitGroup ---

void sync_wait_group_add(sync_wait_group* wg, so_int delta) {
    so_assert(wg != NULL, "sync: nil wait_group");
    uint64_t add = (uint64_t)(int64_t)delta << 32;
    uint64_t s = atomic_fetch_add_explicit(&wg->state, add, memory_order_acq_rel) + add;
    int32_t v = (int32_t)(uint32_t)(s >> 32);
    uint32_t w = (uint32_t)s;
    if (v < 0) {
        so_panic("sync: negative wait_group counter");
    }
    if (v > 0 || w == 0) {
        return;
    }
    // Counter reached zero with waiters present. Do not touch wg after this
    // point: waiters may return and destroy wg as soon as they observe v == 0.
    sync__wg_lock();
    sync__wg_broadcast();
    sync__wg_unlock();
}

void sync_wait_group_done(sync_wait_group* wg) {
    sync_wait_group_add(wg, -1);
}

void sync_wait_group_wait(sync_wait_group* wg) {
    so_assert(wg != NULL, "sync: nil wait_group");
    uint64_t s = atomic_load_explicit(&wg->state, memory_order_acquire);
    if ((int32_t)(uint32_t)(s >> 32) == 0) {
        return;
    }
    sync__wg_lock();
    for (;;) {
        s = atomic_load_explicit(&wg->state, memory_order_acquire);
        if ((int32_t)(uint32_t)(s >> 32) == 0) {
            sync__wg_unlock();
            return;
        }
        if (atomic_compare_exchange_weak_explicit(&wg->state, &s, s + 1, memory_order_relaxed,
                                                  memory_order_relaxed)) {
            break;
        }
    }
    while ((int32_t)(uint32_t)(atomic_load_explicit(&wg->state, memory_order_acquire) >> 32) > 0) {
        sync__wg_wait();
    }
    atomic_fetch_sub_explicit(&wg->state, 1, memory_order_relaxed);
    sync__wg_unlock();
}

// --- Threads ---

sync_thread sync_thread_start(void (*fn)(void*), void* arg) {
    so_assert(fn != NULL, "sync: nil thread func");
    return sync__thread_start(fn, arg);
}

void sync_thread_join(sync_thread th) {
    sync__thread_join(th);
}

void sync_thread_detach(sync_thread th) {
    sync__thread_detach(th);
}

so_int sync_num_cpu(void) {
    return sync__num_cpu();
}

#endif  // __STDC_HOSTED__
