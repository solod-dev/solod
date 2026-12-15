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
#define mem_delete(a, p) ({                                    \
    __auto_type so__p = (p);                                   \
    mem_free((a), so__p, sizeof(*so__p), __alignof__(*so__p)); \
})

// --- Slices ---

// mem_make_slice allocates a zeroed slice of type T (a slice type, like so_bytes)
// with the given length and capacity, like Go's make(T, len, cap).
#define mem_make_slice(a, T, length, capacity) ({                                      \
    so_int so__len = (length);                                                         \
    so_int so__cap = (capacity);                                                       \
    so_assert(0 <= so__len && so__len <= so__cap, "mem_make_slice: len out of range"); \
    T so__s = {0};                                                                     \
    so__s.data = mem_alloc((a), mem__slice_size(so__cap, sizeof(*so__s.data)),         \
                           __alignof__(*so__s.data));                                  \
    so__s.len = so__len;                                                               \
    so__s.cap = so__cap;                                                               \
    so__s;                                                                             \
})

// mem_grow_slice returns s with capacity for at least n more elements,
// reallocating if necessary. s must be empty (data NULL) or allocated by a.
// When it has to reallocate, the old block is freed.
#define mem_grow_slice(a, s, n) ({                                                \
    __auto_type so__s = (s);                                                      \
    so_int so__n = (n);                                                           \
    so_assert(so__n >= 0, "mem_grow_slice: negative count");                      \
    if (so__s.cap - so__s.len < so__n) {                                          \
        so_int so__cap = mem__grow_cap(so__s.cap, so__s.len, so__n);              \
        so__s.data = mem_realloc((a), so__s.data,                                 \
                                 mem__slice_size(so__s.cap, sizeof(*so__s.data)), \
                                 mem__slice_size(so__cap, sizeof(*so__s.data)),   \
                                 __alignof__(*so__s.data));                       \
        so__s.cap = so__cap;                                                      \
    }                                                                             \
    so__s;                                                                        \
})

// mem_delete_slice frees the backing array of a slice allocated by a.
#define mem_delete_slice(a, s) ({                                              \
    __auto_type so__s = (s);                                                   \
    mem_free((a), so__s.data, mem__slice_size(so__s.cap, sizeof(*so__s.data)), \
             __alignof__(*so__s.data));                                        \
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
