#include "so/mem/mem.h"

#if __STDC_HOSTED__
#include <stdlib.h>
#endif

// --- Arena ---

static void* arena_alloc(void* self, so_int size, so_int align) {
    mem_arena* a = self;
    // Align the address, not the offset: the buffer may have any alignment.
    uintptr_t base = (uintptr_t)a->buf.data;
    uintptr_t addr = (base + (uintptr_t)a->offset + (uintptr_t)align - 1) & ~((uintptr_t)align - 1);
    so_int start = (so_int)(addr - base);
    if (start > a->buf.len - size) return NULL;
    a->last = start;
    a->offset = start + size;
    return a->buf.data + start;
}

// is_last reports whether the block at ptr of the given size is the most
// recent allocation. Checking that it ends at the offset rules out a block
// that was already freed or rewound, even if a smaller block now starts at
// the same address.
static bool is_last(mem_arena* a, void* ptr, so_int size) {
    return (so_byte*)ptr == a->buf.data + a->last && a->last + size == a->offset;
}

static void* arena_realloc(void* self, void* ptr, so_int old_size, so_int new_size, so_int align) {
    mem_arena* a = self;
    if (is_last(a, ptr, old_size)) {
        // The most recent allocation: resize in place.
        if (new_size > a->buf.len - a->last) return NULL;
        a->offset = a->last + new_size;
        return ptr;
    }
    // Shrinking an older allocation: keep it where it is.
    if (new_size <= old_size) return ptr;
    // Growing an older allocation: move it.
    void* p = arena_alloc(self, new_size, align);
    if (p != NULL) memcpy(p, ptr, (size_t)old_size);
    return p;
}

static void arena_free(void* self, void* ptr, so_int size, so_int align) {
    (void)align;
    mem_arena* a = self;
    if (is_last(a, ptr, size)) a->offset = a->last;
}

mem_arena mem_new_arena(so_bytes buf) {
    return (mem_arena){.buf = buf};
}

mem_allocator mem_arena_as_allocator(mem_arena* arena) {
    return (mem_allocator){
        .self = arena,
        .alloc = arena_alloc,
        .realloc = arena_realloc,
        .free = arena_free,
    };
}

void mem_arena_reset(mem_arena* arena) {
    arena->offset = 0;
    arena->last = 0;
}

so_int mem_arena_mark(mem_arena* arena) {
    return arena->offset;
}

void mem_arena_rewind(mem_arena* arena, so_int mark) {
    if (mark < 0 || mark > arena->offset) so_panic("mem_arena_rewind: invalid mark");
    // A block allocated after the mark now ends past the offset, so is_last
    // no longer matches it.
    arena->offset = mark;
}

// --- Tracker ---

// A target with a lock-free 64-bit atomic gets atomic counters.
// Every other target gets plain ones, which are not thread-safe.
#if __GCC_ATOMIC_LLONG_LOCK_FREE == 2
#define counter_load(c) __atomic_load_n((c), __ATOMIC_RELAXED)
#define counter_add(c, d) ((void)__atomic_add_fetch((c), (d), __ATOMIC_RELAXED))
#define counter_sub(c, d) ((void)__atomic_sub_fetch((c), (d), __ATOMIC_RELAXED))
#else
#define counter_load(c) (*(c))
#define counter_add(c, d) ((void)(*(c) += (d)))
#define counter_sub(c, d) ((void)(*(c) -= (d)))
#endif

static void* tracker_alloc(void* self, so_int size, so_int align) {
    mem_tracker* t = self;
    void* p = t->a->alloc(t->a->self, size, align);
    if (p == NULL) return NULL;
    counter_add(&t->alloc, (uint64_t)size);
    counter_add(&t->total_alloc, (uint64_t)size);
    counter_add(&t->mallocs, 1);
    return p;
}

static void* tracker_realloc(void* self, void* ptr, so_int old_size, so_int new_size, so_int align) {
    mem_tracker* t = self;
    void* p = t->a->realloc(t->a->self, ptr, old_size, new_size, align);
    if (p == NULL) return NULL;
    if (new_size > old_size) {
        counter_add(&t->alloc, (uint64_t)(new_size - old_size));
        counter_add(&t->total_alloc, (uint64_t)(new_size - old_size));
    } else {
        counter_sub(&t->alloc, (uint64_t)(old_size - new_size));
    }
    counter_add(&t->mallocs, 1);
    counter_add(&t->frees, 1);
    return p;
}

static void tracker_free(void* self, void* ptr, so_int size, so_int align) {
    mem_tracker* t = self;
    // Freeing NULL does not change the statistics.
    if (ptr == NULL) return;
    t->a->free(t->a->self, ptr, size, align);
    counter_sub(&t->alloc, (uint64_t)size);
    counter_add(&t->frees, 1);
}

mem_tracker mem_new_tracker(mem_allocator* a) {
    so_assert(a != NULL, "mem_new_tracker: null allocator");
    return (mem_tracker){.a = a};
}

mem_allocator mem_tracker_as_allocator(mem_tracker* tracker) {
    return (mem_allocator){
        .self = tracker,
        .alloc = tracker_alloc,
        .realloc = tracker_realloc,
        .free = tracker_free,
    };
}

mem_stats mem_tracker_stats(mem_tracker* tracker) {
    return (mem_stats){
        .alloc = counter_load(&tracker->alloc),
        .total_alloc = counter_load(&tracker->total_alloc),
        .mallocs = counter_load(&tracker->mallocs),
        .frees = counter_load(&tracker->frees),
    };
}

// --- mem_system allocator ---

#if __STDC_HOSTED__

// Blocks with at most this alignment come from plain malloc.
#define max_align ((so_int) _Alignof(max_align_t))

static void* alloc_aligned(so_int size, so_int align) {
#if defined(_WIN32)
    return _aligned_malloc((size_t)size, (size_t)align);
#else
    // aligned_alloc requires size to be a multiple of align.
    so_int rounded = (size + align - 1) / align * align;
    return aligned_alloc((size_t)align, (size_t)rounded);
#endif
}

static void free_aligned(void* ptr) {
#if defined(_WIN32)
    _aligned_free(ptr);
#else
    free(ptr);
#endif
}

static void* system_alloc(void* self, so_int size, so_int align) {
    (void)self;
    if (align <= max_align) {
        return malloc((size_t)size);
    }
    return alloc_aligned(size, align);
}

static void* system_realloc(void* self, void* ptr, so_int old_size, so_int new_size, so_int align) {
    (void)self;
    if (align <= max_align) {
        return realloc(ptr, (size_t)new_size);
    }
    void* p = alloc_aligned(new_size, align);
    if (p == NULL) return NULL;
    if (ptr != NULL) {
        memcpy(p, ptr, (size_t)(old_size < new_size ? old_size : new_size));
        free_aligned(ptr);
    }
    return p;
}

static void system_free(void* self, void* ptr, so_int size, so_int align) {
    (void)self;
    (void)size;
    if (align <= max_align) {
        free(ptr);
    } else {
        free_aligned(ptr);
    }
}

mem_allocator mem_system = {
    .self = NULL,
    .alloc = system_alloc,
    .realloc = system_realloc,
    .free = system_free,
};

#else  // !__STDC_HOSTED__

// A freestanding build uses an arena over a static heap.

#if !defined(SO_HEAP_SIZE)
#define SO_HEAP_SIZE (256 << 10)
#endif

static _Alignas(16) so_byte heap[SO_HEAP_SIZE];
static mem_arena heap_arena = {.buf = {heap, SO_HEAP_SIZE, SO_HEAP_SIZE}};

mem_allocator mem_system = {
    .self = &heap_arena,
    .alloc = arena_alloc,
    .realloc = arena_realloc,
    .free = arena_free,
};

#endif  // __STDC_HOSTED__

// --- Helpers ---

// zero_block is what a zero-size allocation returns: a unique non-NULL
// pointer that takes no memory from the allocator.
static so_byte zero_block;

void* mem_alloc(mem_allocator* a, so_int size, so_int align) {
    so_assert(a != NULL, "mem_alloc: null allocator");
    so_assert(size >= 0, "mem_alloc: negative size");
    so_assert(align > 0 && (align & (align - 1)) == 0, "mem_alloc: invalid alignment");
    if (size == 0) return &zero_block;
    void* p = a->alloc(a->self, size, align);
    if (p == NULL) so_panic("mem_alloc: out of memory");
    memset(p, 0, (size_t)size);
    return p;
}

void* mem_realloc(mem_allocator* a, void* ptr, so_int old_size, so_int new_size, so_int align) {
    so_assert(a != NULL, "mem_realloc: null allocator");
    so_assert(old_size >= 0 && new_size >= 0, "mem_realloc: negative size");
    so_assert(align > 0 && (align & (align - 1)) == 0, "mem_realloc: invalid alignment");
    if (ptr == NULL || ptr == &zero_block) return mem_alloc(a, new_size, align);
    if (new_size == 0) {
        mem_free(a, ptr, old_size, align);
        return &zero_block;
    }
    void* p = a->realloc(a->self, ptr, old_size, new_size, align);
    if (p == NULL) so_panic("mem_realloc: out of memory");
    if (new_size > old_size) {
        memset((so_byte*)p + old_size, 0, (size_t)(new_size - old_size));
    }
    return p;
}

void mem_free(mem_allocator* a, void* ptr, so_int size, so_int align) {
    so_assert(a != NULL, "mem_free: null allocator");
    if (ptr == NULL || ptr == &zero_block) return;
    a->free(a->self, ptr, size, align);
}

void mem_delete_string(mem_allocator* a, so_string s) {
    mem_free(a, (void*)s.data, s.len, 1);
}

// wrap_add adds like Go's int: on overflow, it wraps around.
static so_int wrap_add(so_int a, so_int b) {
    return (so_int)((so_uint)a + (so_uint)b);
}

// next_slice_cap returns the capacity for a slice of capacity old_cap that
// must hold new_len elements. It is Go's runtime.nextslicecap: double small
// slices, and grow large ones by a factor that goes from 2x down to 1.25x.
static so_int next_slice_cap(so_int new_len, so_int old_cap) {
    so_int newcap = old_cap;
    so_int doublecap = wrap_add(newcap, newcap);
    if (new_len > doublecap) return new_len;

    const so_int threshold = 256;
    if (old_cap < threshold) return doublecap;
    for (;;) {
        // Transition from growing 2x for small slices
        // to growing 1.25x for large slices.
        newcap = wrap_add(newcap, wrap_add(newcap, 3 * threshold) >> 2);
        // Check newcap >= new_len and whether newcap overflowed:
        // new_len > 0, so an overflowed newcap is larger as unsigned.
        if ((so_uint)newcap >= (so_uint)new_len) break;
    }
    // Use the requested cap when the calculation overflowed.
    if (newcap <= 0) return new_len;
    return newcap;
}

so_int mem__grow_cap(so_int cap, so_int len, so_int n) {
    if (n > PTRDIFF_MAX - len) so_panic("mem: slice too large");
    // Go rounds the capacity up to a malloc size class. Allocators here
    // have no size classes, so a minimum of 4 avoids tiny reallocations.
    so_int c = next_slice_cap(len + n, cap);
    return c < 4 ? 4 : c;
}

so_int mem__slice_size(so_int n, so_uint elem) {
    if (elem != 0 && (so_uint)n > (so_uint)PTRDIFF_MAX / elem) so_panic("mem: slice too large");
    return n * (so_int)elem;
}
