// POSIX implementation of package sync.

#if __STDC_HOSTED__ && !defined(_WIN32)

#include <errno.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>

#include "so/sync/sys.h"

_Static_assert(sizeof(pthread_mutex_t) <= sizeof(((sync_mutex*)0)->opaque),
               "sync_mutex opaque buffer too small for pthread_mutex_t");
_Static_assert(_Alignof(pthread_mutex_t) <= _Alignof(sync_mutex),
               "sync_mutex alignment too small for pthread_mutex_t");
_Static_assert(sizeof(pthread_cond_t) <= sizeof(((sync_cond*)0)->opaque),
               "sync_cond opaque buffer too small for pthread_cond_t");
_Static_assert(offsetof(sync_cond, opaque) % _Alignof(pthread_cond_t) == 0,
               "sync_cond opaque field misaligned for pthread_cond_t");
_Static_assert(sizeof(pthread_t) <= sizeof(((sync_thread*)0)->opaque),
               "sync_thread opaque buffer too small for pthread_t");

static inline pthread_mutex_t* raw_mutex(sync_mutex* m) {
    return (pthread_mutex_t*)(void*)m->opaque;
}

static inline pthread_cond_t* raw_cond(sync_cond* c) {
    return (pthread_cond_t*)(void*)c->opaque;
}

// --- Mutex ---

void sync__mutex_init(sync_mutex* m) {
    if (pthread_mutex_init(raw_mutex(m), NULL) != 0) {
        so_panic("sync: mutex init failed");
    }
}

void sync__mutex_lock(sync_mutex* m) {
    if (pthread_mutex_lock(raw_mutex(m)) != 0) {
        so_panic("sync: mutex lock failed");
    }
}

bool sync__mutex_try_lock(sync_mutex* m) {
    int rc = pthread_mutex_trylock(raw_mutex(m));
    if (rc == 0) {
        return true;
    }
    if (rc == EBUSY) {
        return false;
    }
    so_panic("sync: mutex try_lock failed");
}

void sync__mutex_unlock(sync_mutex* m) {
    if (pthread_mutex_unlock(raw_mutex(m)) != 0) {
        so_panic("sync: mutex unlock failed");
    }
}

void sync__mutex_free(sync_mutex* m) {
    if (pthread_mutex_destroy(raw_mutex(m)) != 0) {
        so_panic("sync: mutex free failed");
    }
}

// --- Cond ---

void sync__cond_init(sync_cond* c) {
#ifdef __APPLE__
    // Darwin lacks pthread_condattr_setclock; sync__cond_wait_for uses
    // pthread_cond_timedwait_relative_np, which already uses the monotonic clock.
    if (pthread_cond_init(raw_cond(c), NULL) != 0) {
        so_panic("sync: cond init failed");
    }
#else
    pthread_condattr_t attr;
    int rc = pthread_condattr_init(&attr);
    if (rc == 0) {
        rc = pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
        if (rc == 0) {
            rc = pthread_cond_init(raw_cond(c), &attr);
        }
        pthread_condattr_destroy(&attr);
    }
    if (rc != 0) {
        so_panic("sync: cond init failed");
    }
#endif
}

void sync__cond_wait(sync_cond* c) {
    if (pthread_cond_wait(raw_cond(c), raw_mutex(c->mu)) != 0) {
        so_panic("sync: cond wait failed");
    }
}

bool sync__cond_wait_for(sync_cond* c, time_duration d) {
    int64_t sec = d / time_second;
    long nsec = (long)(d % time_second);
#ifdef __APPLE__
    struct timespec dur = {
        .tv_sec = (time_t)sec,
        .tv_nsec = nsec,
    };
    int rc = pthread_cond_timedwait_relative_np(raw_cond(c), raw_mutex(c->mu), &dur);
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        so_panic("sync: clock_gettime failed");
    }
    ts.tv_sec += (time_t)sec;
    ts.tv_nsec += nsec;
    if (ts.tv_nsec >= time_second) {
        ts.tv_sec += 1;
        ts.tv_nsec -= (long)time_second;
    }
    int rc = pthread_cond_timedwait(raw_cond(c), raw_mutex(c->mu), &ts);
#endif
    if (rc == 0) {
        return true;
    }
    if (rc == ETIMEDOUT) {
        return false;
    }
    so_panic("sync: cond wait_for failed");
}

void sync__cond_signal(sync_cond* c) {
    if (pthread_cond_signal(raw_cond(c)) != 0) {
        so_panic("sync: cond signal failed");
    }
}

void sync__cond_broadcast(sync_cond* c) {
    if (pthread_cond_broadcast(raw_cond(c)) != 0) {
        so_panic("sync: cond broadcast failed");
    }
}

void sync__cond_free(sync_cond* c) {
    if (pthread_cond_destroy(raw_cond(c)) != 0) {
        so_panic("sync: cond free failed");
    }
}

// --- Once coordination ---

static pthread_mutex_t once_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t once_cv = PTHREAD_COND_INITIALIZER;

void sync__once_lock(void) {
    if (pthread_mutex_lock(&once_mu) != 0) {
        so_panic("sync: once lock failed");
    }
}

void sync__once_unlock(void) {
    if (pthread_mutex_unlock(&once_mu) != 0) {
        so_panic("sync: once unlock failed");
    }
}

void sync__once_wait(void) {
    if (pthread_cond_wait(&once_cv, &once_mu) != 0) {
        so_panic("sync: once wait failed");
    }
}

void sync__once_broadcast(void) {
    if (pthread_cond_broadcast(&once_cv) != 0) {
        so_panic("sync: once broadcast failed");
    }
}

// --- WaitGroup coordination ---

static pthread_mutex_t wg_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wg_cv = PTHREAD_COND_INITIALIZER;

void sync__wg_lock(void) {
    if (pthread_mutex_lock(&wg_mu) != 0) {
        so_panic("sync: wait_group lock failed");
    }
}

void sync__wg_unlock(void) {
    if (pthread_mutex_unlock(&wg_mu) != 0) {
        so_panic("sync: wait_group unlock failed");
    }
}

void sync__wg_wait(void) {
    if (pthread_cond_wait(&wg_cv, &wg_mu) != 0) {
        so_panic("sync: wait_group wait failed");
    }
}

void sync__wg_broadcast(void) {
    if (pthread_cond_broadcast(&wg_cv) != 0) {
        so_panic("sync: wait_group broadcast failed");
    }
}

// --- Threads ---

typedef struct thread_start_ctx {
    void (*fn)(void*);
    void* arg;
    bool ready;
} thread_start_ctx;

static pthread_mutex_t start_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t start_cv = PTHREAD_COND_INITIALIZER;

static void* thread_entry(void* param) {
    thread_start_ctx* ctx = (thread_start_ctx*)param;
    void (*fn)(void*) = ctx->fn;
    void* arg = ctx->arg;

    pthread_mutex_lock(&start_mu);
    ctx->ready = true;
    pthread_cond_broadcast(&start_cv);
    pthread_mutex_unlock(&start_mu);

    fn(arg);
    return NULL;
}

static inline pthread_t load_thread(sync_thread th) {
    pthread_t t;
    memcpy(&t, th.opaque, sizeof(t));
    return t;
}

static inline sync_thread store_thread(pthread_t t) {
    sync_thread th = {0};
    memcpy(th.opaque, &t, sizeof(t));
    return th;
}

sync_thread sync__thread_start(void (*fn)(void*), void* arg) {
    thread_start_ctx ctx = {.fn = fn, .arg = arg, .ready = false};
    pthread_t t;
    if (pthread_create(&t, NULL, thread_entry, &ctx) != 0) {
        so_panic("sync: thread start failed");
    }

    pthread_mutex_lock(&start_mu);
    while (!ctx.ready) {
        pthread_cond_wait(&start_cv, &start_mu);
    }
    pthread_mutex_unlock(&start_mu);

    return store_thread(t);
}

void sync__thread_join(sync_thread th) {
    if (pthread_join(load_thread(th), NULL) != 0) {
        so_panic("sync: thread join failed");
    }
}

void sync__thread_detach(sync_thread th) {
    if (pthread_detach(load_thread(th)) != 0) {
        so_panic("sync: thread detach failed");
    }
}

so_int sync__num_cpu(void) {
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    return n > 0 ? (so_int)n : 1;
}

#endif  // __STDC_HOSTED__ && !defined(_WIN32)
