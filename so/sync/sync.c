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

// --- Channels ---

typedef struct chan_layout {
    so_int buf_off;
    so_int size;
    so_int align;
} chan_layout;

static so_int mul_checked(so_int a, so_int b) {
    if (b > 0 && a > PTRDIFF_MAX / b) {
        so_panic("sync: chan capacity overflow");
    }
    return a * b;
}

static so_int add_checked(so_int a, so_int b) {
    if (b > PTRDIFF_MAX - a) {
        so_panic("sync: chan capacity overflow");
    }
    return a + b;
}

static so_int align_up(so_int off, so_int align) {
    so_int rem = off & (align - 1);
    if (rem == 0) {
        return off;
    }
    return add_checked(off, align - rem);
}

static chan_layout compute_layout(so_int cap, so_int elem_size, so_int elem_align) {
    so_int buf_off = align_up((so_int)sizeof(sync__chan), elem_align);
    so_int buf_size = mul_checked(cap, elem_size);
    so_int total = add_checked(buf_off, buf_size);
    so_int align = (so_int) _Alignof(sync__chan);
    if (elem_align > align) {
        align = elem_align;
    }
    return (chan_layout){
        .buf_off = buf_off,
        .size = total,
        .align = align,
    };
}

sync__chan* sync__chan_init(sync__chan* c, so_int cap) {
    so_assert(c != NULL, "sync: nil chan");
    so_assert(cap > 0, "sync: non-positive chan capacity");
    c->a = NULL;
    sync_mutex_init(&c->mu);
    sync_cond_init(&c->not_empty, &c->mu);
    sync_cond_init(&c->not_full, &c->mu);
    c->cap = cap;
    c->len = 0;
    c->head = 0;
    c->tail = 0;
    c->send_waiters = 0;
    c->recv_waiters = 0;
    c->closed = false;
    return c;
}

sync__chan* sync__chan_new(mem_allocator* a, so_int cap, so_int elem_size, so_int elem_align, void** buf_out) {
    so_assert(a != NULL, "sync: nil allocator");
    so_assert(cap > 0, "sync: non-positive chan capacity");
    chan_layout lay = compute_layout(cap, elem_size, elem_align);
    so_byte* slab = (so_byte*)mem_alloc(a, lay.size, lay.align);
    sync__chan* c = (sync__chan*)(void*)slab;
    sync__chan_init(c, cap);
    c->a = a;
    *buf_out = slab + lay.buf_off;
    return c;
}

void sync__chan_send(sync__chan* c, void* buf, so_int elem_size, const void* val) {
    so_assert(c != NULL && buf != NULL && c->cap > 0, "sync: uninitialized chan");
    sync_mutex_lock(&c->mu);
    if (c->len == c->cap && !c->closed) {
        c->send_waiters++;
        while (c->len == c->cap && !c->closed) {
            sync_cond_wait(&c->not_full);
        }
        c->send_waiters--;
    }
    if (c->closed) {
        sync_mutex_unlock(&c->mu);
        so_panic("sync: send on closed chan");
    }
    memcpy((so_byte*)buf + (size_t)c->tail * (size_t)elem_size, val, (size_t)elem_size);
    c->tail++;
    if (c->tail == c->cap) {
        c->tail = 0;
    }
    c->len++;
    if (c->recv_waiters > 0) {
        sync_cond_signal(&c->not_empty);
    }
    sync_mutex_unlock(&c->mu);
}

bool sync__chan_recv(sync__chan* c, void* buf, so_int elem_size, void* out) {
    so_assert(c != NULL && buf != NULL && c->cap > 0, "sync: uninitialized chan");
    sync_mutex_lock(&c->mu);
    if (c->len == 0 && !c->closed) {
        c->recv_waiters++;
        while (c->len == 0 && !c->closed) {
            sync_cond_wait(&c->not_empty);
        }
        c->recv_waiters--;
    }
    if (c->len == 0) {
        sync_mutex_unlock(&c->mu);
        if (out != NULL) {
            memset(out, 0, (size_t)elem_size);
        }
        return false;
    }
    if (out != NULL) {
        memcpy(out, (const so_byte*)buf + (size_t)c->head * (size_t)elem_size, (size_t)elem_size);
    }
    c->head++;
    if (c->head == c->cap) {
        c->head = 0;
    }
    c->len--;
    if (c->send_waiters > 0) {
        sync_cond_signal(&c->not_full);
    }
    sync_mutex_unlock(&c->mu);
    return true;
}

void sync__chan_close(sync__chan* c) {
    so_assert(c != NULL && c->cap > 0, "sync: uninitialized chan");
    sync_mutex_lock(&c->mu);
    if (c->closed) {
        sync_mutex_unlock(&c->mu);
        so_panic("sync: close of closed chan");
    }
    c->closed = true;
    if (c->recv_waiters > 0) {
        sync_cond_broadcast(&c->not_empty);
    }
    if (c->send_waiters > 0) {
        sync_cond_broadcast(&c->not_full);
    }
    sync_mutex_unlock(&c->mu);
}

so_int sync__chan_len(sync__chan* c) {
    if (c == NULL) {
        return 0;
    }
    sync_mutex_lock(&c->mu);
    so_int n = c->len;
    sync_mutex_unlock(&c->mu);
    return n;
}

so_int sync__chan_cap(const sync__chan* c) {
    if (c == NULL) {
        return 0;
    }
    return c->cap;
}

void sync__chan_free(sync__chan* c, so_int elem_size, so_int elem_align) {
    if (c == NULL) {
        return;
    }
    mem_allocator* a = c->a;
    so_int cap = c->cap;
    sync_cond_free(&c->not_full);
    sync_cond_free(&c->not_empty);
    sync_mutex_free(&c->mu);
    if (a != NULL) {
        chan_layout lay = compute_layout(cap, elem_size, elem_align);
        mem_free(a, c, lay.size, lay.align);
    } else {
        *c = (sync__chan){0};
    }
}

#endif  // __STDC_HOSTED__
