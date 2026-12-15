#include "so/mem/mem.h"
#include "so/testing/testing.h"

typedef struct point {
    int x;
    int y;
} point;

static void example_values(testing_t* t) {
    // Every allocation goes through an explicit allocator.
    // mem_system uses malloc/free.
    mem_allocator* a = &mem_system;

    // Allocate a single zeroed value.
    point* p = mem_new(a, point);
    testing_want_equal(t, p->x, 0);
    p->x = 10;
    p->y = 20;
    testing_want_equal(t, p->x + p->y, 30);

    // Free it with the same allocator.
    mem_delete(a, p);
}

static void example_slices(testing_t* t) {
    mem_allocator* a = &mem_system;

    // Allocate a zeroed slice with len 0 and cap 4.
    so_bytes s = mem_make_slice(a, so_bytes, 0, 4);
    s = so_append(s, 'a', 'b', 'c', 'd');
    testing_want_equal(t, so_bytes_string(s), so_str("abcd"));

    // Grow the slice to make room for 2 more bytes.
    // It may move the data, so always use the returned slice.
    s = mem_grow_slice(a, s, 2);
    testing_want_true(t, s.cap >= 6);
    s = so_append(s, 'e', 'f');
    testing_want_equal(t, so_bytes_string(s), so_str("abcdef"));

    // Free the backing array.
    mem_delete_slice(a, s);
}

// bump is a simple allocator that hands out memory
// from a fixed buffer and never frees it.
// Implements the mem_allocator interface.
typedef struct bump {
    so_byte* buf;
    so_int len;
    so_int off;
} bump;

// bump_alloc implements mem_allocator.alloc.
static void* bump_alloc(void* self, so_int size, so_int align) {
    bump* b = self;
    so_int start = (b->off + align - 1) / align * align;
    if (start + size > b->len) {
        return NULL;  // out of memory
    }
    b->off = start + size;
    memset(b->buf + start, 0, (size_t)size);
    return b->buf + start;
}

// bump_realloc implements mem_allocator.realloc.
static void* bump_realloc(void* self, void* ptr, so_int old_size, so_int new_size, so_int align) {
    void* p = bump_alloc(self, new_size, align);
    if (p != NULL && ptr != NULL) {
        memcpy(p, ptr, (size_t)old_size);
    }
    return p;
}

// bump_free implements mem_allocator.free.
static void bump_free(void* self, void* ptr, so_int size, so_int align) {
    // Memory is reclaimed all at once when the buffer is dropped.
}

static void example_allocator(testing_t* t) {
    // Implement the allocator interface with a custom type.
    _Alignas(16) so_byte abuf[64];
    bump b = {abuf, sizeof(abuf), 0};
    mem_allocator a = {
        .self = &b,
        .alloc = bump_alloc,
        .realloc = bump_realloc,
        .free = bump_free,
    };

    // Use it like any other allocator.
    point* p = mem_new(&a, point);
    p->x = 42;
    testing_want_equal(t, p->x, 42);
    testing_want_equal(t, b.off, (so_int)sizeof(point));

    // mem_x helpers panic when the allocator runs out of memory.
    testing_want_panic(t, mem_alloc(&a, 1000, 1));
}

static const testing_test tests[] = {
    {"values", example_values},
    {"slices", example_slices},
    {"allocator", example_allocator},
};

const testing_suite mem_examples = {"mem_examples", tests, so_countof(tests)};
