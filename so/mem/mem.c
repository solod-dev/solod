#include "so/mem/mem.h"

#if __STDC_HOSTED__
#include <stdlib.h>
#endif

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

#else  // !__STDC_HOSTED__

// A freestanding build uses a bump allocator over a static heap.
// mem_free and realloc reclaim memory only for the most recent block.

#if !defined(SO_HEAP_SIZE)
#define SO_HEAP_SIZE (256 << 10)
#endif

static _Alignas(16) so_byte heap[SO_HEAP_SIZE];
static so_int heap_top;   // offset of the first free byte
static so_int heap_last;  // offset of the most recent block

static void* system_alloc(void* self, so_int size, so_int align) {
    (void)self;
    // Align the address, not the offset: the heap itself is only 16-aligned.
    uintptr_t base = (uintptr_t)heap;
    so_int start = (so_int)(((base + (uintptr_t)heap_top + (uintptr_t)align - 1) & ~((uintptr_t)align - 1)) - base);
    if (start > SO_HEAP_SIZE - size) return NULL;
    heap_last = start;
    heap_top = start + size;
    return heap + start;
}

static void* system_realloc(void* self, void* ptr, so_int old_size, so_int new_size, so_int align) {
    if (ptr != NULL && (so_byte*)ptr == heap + heap_last && heap_last <= SO_HEAP_SIZE - new_size) {
        heap_top = heap_last + new_size;
        return ptr;
    }
    void* p = system_alloc(self, new_size, align);
    if (p != NULL && ptr != NULL) {
        memcpy(p, ptr, (size_t)(old_size < new_size ? old_size : new_size));
    }
    return p;
}

static void system_free(void* self, void* ptr, so_int size, so_int align) {
    (void)self;
    (void)size;
    (void)align;
    if (ptr != NULL && (so_byte*)ptr == heap + heap_last) {
        heap_top = heap_last;
    }
}

#endif  // __STDC_HOSTED__

mem_allocator mem_system = {
    .self = NULL,
    .alloc = system_alloc,
    .realloc = system_realloc,
    .free = system_free,
};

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

so_int mem__grow_cap(so_int cap, so_int need) {
    so_int c = cap < 4 ? 4 : cap * 2;
    return c < need ? need : c;
}

so_int mem__slice_size(so_int n, so_uint elem) {
    if (elem != 0 && (so_uint)n > (so_uint)PTRDIFF_MAX / elem) so_panic("mem: slice too large");
    return n * (so_int)elem;
}
