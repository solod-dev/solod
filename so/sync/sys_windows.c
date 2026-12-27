// Windows implementation of package sync.

#if __STDC_HOSTED__ && defined(_WIN32)

#include <windows.h>

#include "so/sync/sys.h"

_Static_assert(sizeof(SRWLOCK) <= sizeof(((sync_mutex*)0)->opaque),
               "sync_mutex opaque field too small for SRWLOCK");
_Static_assert(_Alignof(SRWLOCK) <= _Alignof(sync_mutex),
               "sync_mutex alignment too small for SRWLOCK");
_Static_assert(sizeof(CONDITION_VARIABLE) <= sizeof(((sync_cond*)0)->opaque),
               "sync_cond opaque field too small for CONDITION_VARIABLE");
_Static_assert(offsetof(sync_cond, opaque) % _Alignof(CONDITION_VARIABLE) == 0,
               "sync_cond opaque field misaligned for CONDITION_VARIABLE");
_Static_assert(sizeof(HANDLE) == sizeof(((sync_thread*)0)->opaque),
               "sync_thread opaque field size mismatch for HANDLE");

static inline SRWLOCK* raw_mutex(sync_mutex* m) {
    return (SRWLOCK*)(void*)&m->opaque;
}

static inline CONDITION_VARIABLE* raw_cond(sync_cond* c) {
    return (CONDITION_VARIABLE*)(void*)&c->opaque;
}

// --- Mutex ---

void sync__mutex_init(sync_mutex* m) {
    InitializeSRWLock(raw_mutex(m));
}

void sync__mutex_lock(sync_mutex* m) {
    AcquireSRWLockExclusive(raw_mutex(m));
}

bool sync__mutex_try_lock(sync_mutex* m) {
    return TryAcquireSRWLockExclusive(raw_mutex(m)) != 0;
}

void sync__mutex_unlock(sync_mutex* m) {
    ReleaseSRWLockExclusive(raw_mutex(m));
}

void sync__mutex_free(sync_mutex* m) {
    // SRWLOCK requires no cleanup.
    m->opaque = NULL;
}

// --- Cond ---

void sync__cond_init(sync_cond* c) {
    InitializeConditionVariable(raw_cond(c));
}

void sync__cond_wait(sync_cond* c) {
    if (!SleepConditionVariableSRW(raw_cond(c), raw_mutex(c->mu), INFINITE, 0)) {
        so_panic("sync: cond wait failed");
    }
}

bool sync__cond_wait_for(sync_cond* c, time_duration d) {
    // Round up so sub-millisecond positive durations don't truncate to 0.
    int64_t ms = d / time_millisecond + (d % time_millisecond != 0 ? 1 : 0);
    while (ms > 0) {
        DWORD chunk = ms >= (int64_t)INFINITE ? INFINITE - 1 : (DWORD)ms;
        if (SleepConditionVariableSRW(raw_cond(c), raw_mutex(c->mu), chunk, 0)) {
            return true;
        }
        if (GetLastError() != ERROR_TIMEOUT) {
            so_panic("sync: cond wait_for failed");
        }
        ms -= (int64_t)chunk;
    }
    return false;
}

void sync__cond_signal(sync_cond* c) {
    WakeConditionVariable(raw_cond(c));
}

void sync__cond_broadcast(sync_cond* c) {
    WakeAllConditionVariable(raw_cond(c));
}

void sync__cond_free(sync_cond* c) {
    // CONDITION_VARIABLE requires no cleanup.
    c->opaque = NULL;
}

// --- Once coordination ---

static SRWLOCK once_mu = SRWLOCK_INIT;
static CONDITION_VARIABLE once_cv = CONDITION_VARIABLE_INIT;

void sync__once_lock(void) {
    AcquireSRWLockExclusive(&once_mu);
}

void sync__once_unlock(void) {
    ReleaseSRWLockExclusive(&once_mu);
}

void sync__once_wait(void) {
    if (!SleepConditionVariableSRW(&once_cv, &once_mu, INFINITE, 0)) {
        so_panic("sync: once wait failed");
    }
}

void sync__once_broadcast(void) {
    WakeAllConditionVariable(&once_cv);
}

// --- WaitGroup coordination ---

static SRWLOCK wg_mu = SRWLOCK_INIT;
static CONDITION_VARIABLE wg_cv = CONDITION_VARIABLE_INIT;

void sync__wg_lock(void) {
    AcquireSRWLockExclusive(&wg_mu);
}

void sync__wg_unlock(void) {
    ReleaseSRWLockExclusive(&wg_mu);
}

void sync__wg_wait(void) {
    if (!SleepConditionVariableSRW(&wg_cv, &wg_mu, INFINITE, 0)) {
        so_panic("sync: wait_group wait failed");
    }
}

void sync__wg_broadcast(void) {
    WakeAllConditionVariable(&wg_cv);
}

// --- Threads ---

typedef struct thread_start_ctx {
    void (*fn)(void*);
    void* arg;
    bool ready;
} thread_start_ctx;

static SRWLOCK start_mu = SRWLOCK_INIT;
static CONDITION_VARIABLE start_cv = CONDITION_VARIABLE_INIT;

static DWORD WINAPI thread_entry(LPVOID param) {
    thread_start_ctx* ctx = (thread_start_ctx*)param;
    void (*fn)(void*) = ctx->fn;
    void* arg = ctx->arg;

    AcquireSRWLockExclusive(&start_mu);
    ctx->ready = true;
    WakeAllConditionVariable(&start_cv);
    ReleaseSRWLockExclusive(&start_mu);

    fn(arg);
    return 0;
}

sync_thread sync__thread_start(void (*fn)(void*), void* arg) {
    thread_start_ctx ctx = {.fn = fn, .arg = arg, .ready = false};
    HANDLE h = CreateThread(NULL, 0, thread_entry, &ctx, 0, NULL);
    if (h == NULL) {
        so_panic("sync: thread start failed");
    }

    AcquireSRWLockExclusive(&start_mu);
    while (!ctx.ready) {
        if (!SleepConditionVariableSRW(&start_cv, &start_mu, INFINITE, 0)) {
            so_panic("sync: thread start wait failed");
        }
    }
    ReleaseSRWLockExclusive(&start_mu);

    return (sync_thread){.opaque = (void*)h};
}

void sync__thread_join(sync_thread th) {
    HANDLE h = (HANDLE)th.opaque;
    if (WaitForSingleObject(h, INFINITE) != WAIT_OBJECT_0) {
        so_panic("sync: thread join failed");
    }
    if (!CloseHandle(h)) {
        so_panic("sync: thread close failed");
    }
}

void sync__thread_detach(sync_thread th) {
    if (!CloseHandle((HANDLE)th.opaque)) {
        so_panic("sync: thread detach failed");
    }
}

so_int sync__num_cpu(void) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    return si.dwNumberOfProcessors > 0 ? (so_int)si.dwNumberOfProcessors : 1;
}

#endif  // __STDC_HOSTED__ && defined(_WIN32)
