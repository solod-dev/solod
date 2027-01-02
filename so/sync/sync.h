// Package sync provides basic synchronization primitives, OS threads, and
// typed buffered channels: mutual exclusion locks, condition variables,
// once-only execution, wait groups, threads, and channels. It needs a hosted
// environment (POSIX or Windows).
//
// Values containing a sync_mutex, sync_cond, sync_once, or sync_wait_group
// must not be copied after first use.
//
// For atomic operations, use C11 <stdatomic.h> directly.
#pragma once

#include "so/builtin/builtin.h"
#include "so/mem/mem.h"
#include "so/time/time.h"

#if !__STDC_HOSTED__
#error "sync: hosted environment required"
#endif

// --- Mutex ---

// sync_mutex is a non-recursive mutual exclusion lock.
//
// The zero value is not usable; call sync_mutex_init before use and
// sync_mutex_free when done. A sync_mutex must not be copied after init.
typedef struct sync_mutex {
#ifdef _WIN32
    void* opaque;
#else
    _Alignas(max_align_t) unsigned char opaque[64];
#endif
} sync_mutex;

// sync_mutex_init prepares m for use, leaving it unlocked.
void sync_mutex_init(sync_mutex* m);

// sync_mutex_lock locks m, blocking until the lock is available.
void sync_mutex_lock(sync_mutex* m);

// sync_mutex_try_lock tries to lock m and reports whether it succeeded.
// It returns false without blocking if m is already held.
bool sync_mutex_try_lock(sync_mutex* m);

// sync_mutex_unlock unlocks m. The calling thread must hold m.
void sync_mutex_unlock(sync_mutex* m);

// sync_mutex_free releases the resources held by m. m is unusable afterward.
void sync_mutex_free(sync_mutex* m);

// --- Cond ---

// sync_cond is a condition variable, a rendezvous point for threads waiting
// for or announcing the occurrence of an event.
//
// Each sync_cond is associated with a sync_mutex, which must be held when
// changing the condition and when calling sync_cond_wait or sync_cond_wait_for.
// The zero value is not usable; call sync_cond_init before use and sync_cond_free
// when done. A sync_cond must not be copied after init.
typedef struct sync_cond {
    sync_mutex* mu;
#ifdef _WIN32
    void* opaque;
#else
    _Alignas(max_align_t) unsigned char opaque[64];
#endif
} sync_cond;

// sync_cond_init prepares c for use, associating it with mu.
void sync_cond_init(sync_cond* c, sync_mutex* mu);

// sync_cond_wait atomically unlocks c's mutex and suspends the calling thread
// until c is signaled, then re-locks the mutex before returning. The caller
// must hold the mutex when calling sync_cond_wait.
//
// Because waiting can wake spuriously, always check the condition in a loop.
void sync_cond_wait(sync_cond* c);

// sync_cond_wait_for behaves like sync_cond_wait, but stops waiting once d
// has elapsed on the monotonic clock.
//
// It returns true if woken before the timeout (including spurious wakeups)
// and false if the timeout expired. A non-positive d returns false without
// blocking. As with sync_cond_wait, the caller must hold the mutex and it is
// re-locked before returning.
bool sync_cond_wait_for(sync_cond* c, time_duration d);

// sync_cond_signal wakes at least one thread waiting on c, if any.
void sync_cond_signal(sync_cond* c);

// sync_cond_broadcast wakes all threads waiting on c, if any.
void sync_cond_broadcast(sync_cond* c);

// sync_cond_free releases the resources held by c. c is unusable afterward.
void sync_cond_free(sync_cond* c);

// --- Once ---

// sync_once runs a function exactly once, even when sync_once_do is called
// concurrently from multiple threads.
//
// The zero value is ready to use: no init or free is needed, so sync_once
// can be used for file-scope globals as well as struct fields. A sync_once
// must not be copied after first use.
typedef struct sync_once {
    _Atomic uint32_t state;
} sync_once;

// sync_once_do calls fn(arg) if and only if sync_once_do is being called for
// the first time for this o. If called concurrently, other callers block
// until the single call to fn returns; every call returns only after fn has
// completed, with its memory writes visible to all callers.
//
// fn must not call sync_once_do on the same o, or it will deadlock. Calling
// sync_once_do on a different sync_once is safe.
void sync_once_do(sync_once* o, void (*fn)(void*), void* arg);

// --- WaitGroup ---

// sync_wait_group waits for a collection of operations to finish.
//
// Call sync_wait_group_add to set the number of operations to wait for, then
// each operation calls sync_wait_group_done when finished. Meanwhile,
// sync_wait_group_wait blocks until the counter reaches zero.
//
// The zero value is ready to use: no init or free is needed. A sync_wait_group
// may be reused after sync_wait_group_wait returns, provided no new add races
// with wait returning. A sync_wait_group must not be copied after first use.
typedef struct sync_wait_group {
    _Atomic uint64_t state;  // high 32 bits: counter (int32_t); low 32 bits: waiters
} sync_wait_group;

// sync_wait_group_add adds delta, which may be negative, to wg's counter.
// If the counter becomes zero, all threads blocked on sync_wait_group_wait
// are released. If the counter goes negative, it panics.
void sync_wait_group_add(sync_wait_group* wg, so_int delta);

// sync_wait_group_done decrements wg's counter by one.
void sync_wait_group_done(sync_wait_group* wg);

// sync_wait_group_wait blocks until wg's counter is zero.
void sync_wait_group_wait(sync_wait_group* wg);

// --- Threads ---

// sync_thread is a handle to a running OS thread. Start a thread with
// sync_thread_start, then either wait for it to finish with sync_thread_join
// or release its handle with sync_thread_detach. Every started thread must
// be joined or detached exactly once, or its OS resources will leak.
typedef struct sync_thread {
#ifdef _WIN32
    void* opaque;
#else
    _Alignas(max_align_t) unsigned char opaque[16];
#endif
} sync_thread;

// sync_thread_start launches an OS thread running fn(arg) and returns its
// handle. arg must point to storage that outlives the thread's use of it.
sync_thread sync_thread_start(void (*fn)(void*), void* arg);

// sync_thread_join blocks until th terminates and releases its resources.
// Call join exactly once per thread, and never on a detached thread.
void sync_thread_join(sync_thread th);

// sync_thread_detach detaches th so its resources are reclaimed automatically
// when it terminates. A detached thread must not be joined.
void sync_thread_detach(sync_thread th);

// sync_num_cpu returns the number of logical CPUs available to the current
// process (at least 1).
so_int sync_num_cpu(void);

// --- Channels ---

// sync__chan holds the untyped synchronization and ring-buffer state referenced
// by every channel handle. All fields are private.
typedef struct sync__chan {
    mem_allocator* a;  // NULL for stack-backed channels
    sync_mutex mu;
    sync_cond not_empty;
    sync_cond not_full;
    so_int cap;
    so_int len;
    so_int head;
    so_int tail;
    so_int send_waiters;
    so_int recv_waiters;
    bool closed;
} sync__chan;

// sync_define_chan declares a typed, fixed-capacity buffered channel type with
// the given name and element type:
//
//	sync_define_chan(int_chan, so_int);
//
// Create a channel with sync_new_chan (allocator-backed, runtime capacity) or
// sync_stack_chan (stack-backed, compile-time capacity), and call sync_chan_free
// when done. A channel value is a lightweight handle; copying it shares the
// underlying channel. The zero value has length and capacity 0, ignores
// sync_chan_free, and panics on send, recv, or close. Its fields are private.
#define sync_define_chan(Name, T) \
    typedef struct Name { \
        sync__chan* raw; \
        T* buf; \
    } Name

// sync_new_chan returns a channel of type T with capacity cap, allocating
// its state and buffer with a. It panics if a is NULL or cap <= 0. Call
// sync_chan_free when done.
#define sync_new_chan(T, a, cap) ({ \
    T sync_new_chan__c = {0}; \
    void* sync_new_chan__buf = NULL; \
    sync_new_chan__c.raw = sync__chan_new((a), (cap), (so_int)sizeof(*sync_new_chan__c.buf), \
                                          (so_int) __alignof__(*sync_new_chan__c.buf), &sync_new_chan__buf); \
    sync_new_chan__c.buf = sync_new_chan__buf; \
    sync_new_chan__c; \
})

// sync_stack_chan returns a channel of type T with capacity n backed by stack
// storage. n must be a positive compile-time constant. The channel does not
// allocate heap memory and is valid until the end of the enclosing block; do
// not return it. Call sync_chan_free when done to release its mutex and
// condition variables.
#define sync_stack_chan(T, n) \
    ((T){ \
        .raw = sync__chan_init(&(sync__chan){0}, (n)), \
        .buf = (__typeof__(*(((T*)0)->buf))[(n)]){}, \
    })

// sync_chan_send sends val to ch, blocking if the buffer is full.
// It panics if ch is closed (including if closed while blocked) or zero.
#define sync_chan_send(ch, val) ({ \
    __auto_type sync_chan_send__c = (ch); \
    so_assert(sync_chan_send__c != NULL, "sync: nil chan"); \
    __typeof__(*sync_chan_send__c->buf) sync_chan_send__v = (val); \
    sync__chan_send(sync_chan_send__c->raw, sync_chan_send__c->buf, \
                    (so_int)sizeof(sync_chan_send__v), &sync_chan_send__v); \
})

// sync_chan_recv receives a value from ch, blocking while empty and open.
// If a value is received, it stores it in *out (if out is not NULL) and
// returns true. If ch is closed and empty, it zeroes *out (if out is not NULL)
// and returns false. It panics if ch is zero.
#define sync_chan_recv(ch, out) ({ \
    __auto_type sync_chan_recv__c = (ch); \
    so_assert(sync_chan_recv__c != NULL, "sync: nil chan"); \
    __typeof__(sync_chan_recv__c->buf) sync_chan_recv__out = (out); \
    sync__chan_recv(sync_chan_recv__c->raw, sync_chan_recv__c->buf, \
                    (so_int)sizeof(*sync_chan_recv__c->buf), sync_chan_recv__out); \
})

// sync_chan_close closes ch, waking all blocked receivers and senders.
// Receivers continue to drain buffered values before sync_chan_recv returns
// false. It panics if ch is already closed or zero.
#define sync_chan_close(ch) ({ \
    __auto_type sync_chan_close__c = (ch); \
    so_assert(sync_chan_close__c != NULL, "sync: nil chan"); \
    sync__chan_close(sync_chan_close__c->raw); \
})

// sync_chan_len returns the number of elements currently buffered in ch.
#define sync_chan_len(ch) ({ \
    __auto_type sync_chan_len__c = (ch); \
    so_assert(sync_chan_len__c != NULL, "sync: nil chan"); \
    sync__chan_len(sync_chan_len__c->raw); \
})

// sync_chan_cap returns the buffer capacity of ch.
#define sync_chan_cap(ch) ({ \
    __auto_type sync_chan_cap__c = (ch); \
    so_assert(sync_chan_cap__c != NULL, "sync: nil chan"); \
    sync__chan_cap(sync_chan_cap__c->raw); \
})

// sync_chan_free releases the synchronization resources held by ch and, if ch
// was created with sync_new_chan, frees its memory. Safe to call on a zero
// channel or more than once.
#define sync_chan_free(ch) ({ \
    __auto_type sync_chan_free__c = (ch); \
    so_assert(sync_chan_free__c != NULL, "sync: nil chan"); \
    sync__chan_free(sync_chan_free__c->raw, (so_int)sizeof(*sync_chan_free__c->buf), \
                    (so_int) __alignof__(*sync_chan_free__c->buf)); \
    sync_chan_free__c->raw = NULL; \
    sync_chan_free__c->buf = NULL; \
    (void)0; \
})

// --- Internals used by the channel macros ---

sync__chan* sync__chan_new(mem_allocator* a, so_int cap, so_int elem_size, so_int elem_align, void** buf_out);
sync__chan* sync__chan_init(sync__chan* c, so_int cap);
void sync__chan_send(sync__chan* c, void* buf, so_int elem_size, const void* val);
bool sync__chan_recv(sync__chan* c, void* buf, so_int elem_size, void* out);
void sync__chan_close(sync__chan* c);
so_int sync__chan_len(sync__chan* c);
so_int sync__chan_cap(const sync__chan* c);
void sync__chan_free(sync__chan* c, so_int elem_size, so_int elem_align);
