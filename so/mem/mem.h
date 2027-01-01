// Package mem provides the allocator interface, the system allocator,
// and helpers for allocating memory through an allocator.
//
// The allocator is always explicitly passed as a first argument.
// Pass &mem_system for the system allocator. A NULL allocator panics.
// The helpers panic when the allocator runs out of memory.
//
// Naming conventions:
//
//	raw bytes:     mem_alloc      mem_realloc     mem_free
//	single value:  mem_new                        mem_delete
//	slice:         mem_make_slice  mem_grow_slice   mem_delete_slice
//	string:                                         mem_delete_string
//
// Strings are allocated by the functions that build them, such as
// strings_clone, and freed with mem_delete_string.
#pragma once

#include "so/builtin/builtin.h"

// mem_allocator allocates and frees memory. The raw functions return NULL when
// out of memory. Callers pass back the same size and alignment that they
// allocated with.
typedef struct mem_allocator {
    void* self;
    void* (*alloc)(void* self, so_int size, so_int align);
    void* (*realloc)(void* self, void* ptr, so_int old_size, so_int new_size, so_int align);
    void (*free)(void* self, void* ptr, so_int size, so_int align);
} mem_allocator;

// mem_system is the system allocator: malloc and friends in a hosted build, and
// a fixed-size heap of SO_HEAP_SIZE bytes in a freestanding build.
extern mem_allocator mem_system;

// --- Arena ---

// mem_arena is an allocator that bump-allocates linearly within a fixed
// buffer. It can reset as a whole or free the most recent allocation.
// Reallocating the most recent allocation resizes it in place, so a slice
// or string that grows at the end of the arena stays contiguous.
//
// Use mem_arena_reset to reclaim all memory at once, or mem_arena_mark
// and mem_arena_rewind to reclaim everything allocated after a point.
//
// The buffer needs no particular alignment. When it is full, the allocator
// returns NULL, so the mem_x helpers panic. mem_arena is not thread-safe.
typedef struct mem_arena {
    so_bytes buf;
    so_int offset;  // first free byte
    so_int last;    // start of the most recent allocation
} mem_arena;

// mem_new_arena returns an arena that allocates from buf.
mem_arena mem_new_arena(so_bytes buf);

// mem_arena_as_allocator returns an allocator that allocates from arena.
mem_allocator mem_arena_as_allocator(mem_arena* arena);

// mem_arena_reset reclaims all memory of the arena, invalidating every
// allocation made from it.
void mem_arena_reset(mem_arena* arena);

// mem_arena_mark returns the current position of the arena, to be passed
// to mem_arena_rewind.
so_int mem_arena_mark(mem_arena* arena);

// mem_arena_rewind reclaims all memory allocated after mem_arena_mark
// returned mark, invalidating those allocations. It panics if mark is not
// a position at or before the current one.
void mem_arena_rewind(mem_arena* arena, so_int mark);

// mem_stack_allocator returns an arena allocator backed by a stack buffer of
// n bytes. n must be a positive compile-time constant. The allocator and its
// allocations are valid until the end of the enclosing block; do not return
// them.
#define mem_stack_allocator(n) mem_arena_as_allocator(&(mem_arena){.buf = so_make_bytes(n)})

// --- Tracker ---

// mem_stats records statistics about an allocator.
// The number of live blocks is mallocs - frees.
typedef struct mem_stats {
    uint64_t alloc;        // bytes of allocated blocks
    uint64_t total_alloc;  // cumulative bytes allocated; does not decrease on free
    uint64_t mallocs;      // cumulative count of blocks allocated
    uint64_t frees;        // cumulative count of blocks freed
} mem_stats;

// mem_tracker is an allocator that wraps another allocator and tracks all
// allocations and frees made through it. A realloc counts as one malloc
// and one free. Failed allocations do not change the statistics.
//
// mem_tracker is thread-safe as long as the wrapped allocator is thread-safe
// and the target has a lock-free 64-bit atomic. On a target without one,
// the statistics may be inaccurate if the tracker is shared across threads.
typedef struct mem_tracker {
    mem_allocator* a;
    // Counters, updated atomically. Read them with mem_tracker_stats.
    _Alignas(8) uint64_t alloc;
    uint64_t total_alloc;
    uint64_t mallocs;
    uint64_t frees;
} mem_tracker;

// mem_new_tracker returns a tracker that allocates from a.
mem_tracker mem_new_tracker(mem_allocator* a);

// mem_tracker_as_allocator returns an allocator that allocates through tracker.
mem_allocator mem_tracker_as_allocator(mem_tracker* tracker);

// mem_tracker_stats returns a snapshot of the tracker's statistics. Each
// counter is read independently: when the tracker is used concurrently,
// the counters may not match up with each other.
mem_stats mem_tracker_stats(mem_tracker* tracker);

// --- Helpers ---

// mem_alloc allocates size bytes of zeroed memory with the given alignment.
// It panics when out of memory.
void* mem_alloc(mem_allocator* a, so_int size, so_int align);

// mem_realloc resizes the block at ptr from old_size to new_size bytes. Bytes
// past old_size are zeroed. A NULL ptr allocates a new block. It panics
// when out of memory.
void* mem_realloc(mem_allocator* a, void* ptr, so_int old_size, so_int new_size, so_int align);

// mem_free frees the block at ptr. A NULL ptr does nothing.
void mem_free(mem_allocator* a, void* ptr, so_int size, so_int align);

// --- Single values ---

// mem_new allocates a zeroed value of type T and returns a pointer to it.
#define mem_new(a, T) ((T*)mem_alloc((a), sizeof(T), _Alignof(T)))

// mem_delete frees a value allocated with mem_new.
#define mem_delete(a, p) ({ \
    __auto_type mem_delete__p = (p); \
    mem_free((a), mem_delete__p, sizeof(*mem_delete__p), __alignof__(*mem_delete__p)); \
})

// --- Slices ---

// mem_make_slice allocates a zeroed slice of type T (a slice type, like so_bytes)
// with the given length and capacity, like Go's make(T, len, cap).
#define mem_make_slice(a, T, length, capacity) ({ \
    so_int mem_make_slice__len = (length); \
    so_int mem_make_slice__cap = (capacity); \
    so_assert(0 <= mem_make_slice__len && mem_make_slice__len <= mem_make_slice__cap, "mem_make_slice: len out of range"); \
    T mem_make_slice__s = {0}; \
    mem_make_slice__s.data = mem_alloc((a), mem__slice_size(mem_make_slice__cap, sizeof(*mem_make_slice__s.data)), \
                                       __alignof__(*mem_make_slice__s.data)); \
    mem_make_slice__s.len = mem_make_slice__len; \
    mem_make_slice__s.cap = mem_make_slice__cap; \
    mem_make_slice__s; \
})

// mem_grow_slice returns s with capacity for at least n more elements,
// reallocating if necessary. s must be empty (data NULL) or allocated by a.
// When it has to reallocate, the old block is freed.
#define mem_grow_slice(a, s, n) ({ \
    __auto_type mem_grow_slice__s = (s); \
    so_int mem_grow_slice__n = (n); \
    so_assert(mem_grow_slice__n >= 0, "mem_grow_slice: negative count"); \
    if (mem_grow_slice__s.cap - mem_grow_slice__s.len < mem_grow_slice__n) { \
        so_int mem_grow_slice__cap = mem__grow_cap(mem_grow_slice__s.cap, mem_grow_slice__s.len, mem_grow_slice__n); \
        mem_grow_slice__s.data = mem_realloc((a), mem_grow_slice__s.data, \
                                             mem__slice_size(mem_grow_slice__s.cap, sizeof(*mem_grow_slice__s.data)), \
                                             mem__slice_size(mem_grow_slice__cap, sizeof(*mem_grow_slice__s.data)), \
                                             __alignof__(*mem_grow_slice__s.data)); \
        mem_grow_slice__s.cap = mem_grow_slice__cap; \
    } \
    mem_grow_slice__s; \
})

// mem_delete_slice frees the backing array of a slice allocated by a.
#define mem_delete_slice(a, s) ({ \
    __auto_type mem_delete_slice__s = (s); \
    mem_free((a), mem_delete_slice__s.data, mem__slice_size(mem_delete_slice__s.cap, sizeof(*mem_delete_slice__s.data)), \
             __alignof__(*mem_delete_slice__s.data)); \
})

// --- Strings ---

// mem_delete_string frees a string allocated by a.
void mem_delete_string(mem_allocator* a, so_string s);

// --- Internals used by the macros ---

// mem__grow_cap returns the new capacity for a slice of capacity cap and
// length len that must hold n more elements, using Go's growth formula.
// It panics if len + n overflows.
so_int mem__grow_cap(so_int cap, so_int len, so_int n);

// mem__slice_size returns n * elem in bytes. It panics on overflow.
so_int mem__slice_size(so_int n, so_uint elem);
