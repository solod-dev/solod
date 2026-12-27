// Platform layer of package sync, defined in sys_posix.c and sys_windows.c.
// Internal to the package.
#pragma once

#include "so/sync/sync.h"

void sync__mutex_init(sync_mutex* m);
void sync__mutex_lock(sync_mutex* m);
bool sync__mutex_try_lock(sync_mutex* m);
void sync__mutex_unlock(sync_mutex* m);
void sync__mutex_free(sync_mutex* m);

void sync__cond_init(sync_cond* c);
void sync__cond_wait(sync_cond* c);
bool sync__cond_wait_for(sync_cond* c, time_duration d);
void sync__cond_signal(sync_cond* c);
void sync__cond_broadcast(sync_cond* c);
void sync__cond_free(sync_cond* c);

// Internal static mutex and condition variable coordinating sync_once_do's
// slow path, so zero-initialized sync_once values need no init or free.
void sync__once_lock(void);
void sync__once_unlock(void);
void sync__once_wait(void);
void sync__once_broadcast(void);

// Internal static mutex and condition variable coordinating sync_wait_group's
// slow path, so zero-initialized sync_wait_group values need no init or free
// and wait_group_done never touches wg after releasing waiters.
void sync__wg_lock(void);
void sync__wg_unlock(void);
void sync__wg_wait(void);
void sync__wg_broadcast(void);

sync_thread sync__thread_start(void (*fn)(void*), void* arg);
void sync__thread_join(sync_thread th);
void sync__thread_detach(sync_thread th);
so_int sync__num_cpu(void);
