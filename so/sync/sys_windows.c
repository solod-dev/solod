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

#endif  // __STDC_HOSTED__ && defined(_WIN32)
