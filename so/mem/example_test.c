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

static void example_arena(testing_t* t) {
    // An arena allocates from a fixed buffer, and frees everything at once.
    mem_arena arena = mem_new_arena(so_make_bytes(1024));
    mem_allocator a = mem_arena_as_allocator(&arena);

    // Allocate as usual; there is no need to free each value.
    point* p = mem_new(&a, point);
    p->x = 1;
    so_bytes s = mem_make_slice(&a, so_bytes, 0, 16);
    s = so_append(s, 'h', 'i');

    // Use a mark to free temporary allocations, keeping earlier ones.
    so_int mark = mem_arena_mark(&arena);
    so_bytes tmp = mem_make_slice(&a, so_bytes, 100, 100);
    tmp.data[0] = 1;
    mem_arena_rewind(&arena, mark);
    testing_want_equal(t, p->x, 1);
    testing_want_equal(t, so_bytes_string(s), so_str("hi"));

    // Reclaim all memory.
    mem_arena_reset(&arena);
    testing_want_equal(t, mem_arena_mark(&arena), 0);
}

static void example_stack_allocator(testing_t* t) {
    // mem_stack_allocator is a shorthand for a throwaway stack-backed arena.
    mem_allocator a = mem_stack_allocator(256);

    point* p = mem_new(&a, point);
    p->x = 1;
    p->y = 2;
    so_bytes s = mem_make_slice(&a, so_bytes, 0, 16);
    s = so_extend(s, so_str("hello"));

    testing_want_equal(t, p->x + p->y, 3);
    testing_want_equal(t, so_bytes_string(s), so_str("hello"));
}

static void example_tracker(testing_t* t) {
    // A tracker wraps another allocator and counts allocations.
    mem_tracker tr = mem_new_tracker(&mem_system);
    mem_allocator a = mem_tracker_as_allocator(&tr);

    so_bytes s = mem_make_slice(&a, so_bytes, 0, 8);
    s = mem_grow_slice(&a, s, 100);
    mem_stats st = mem_tracker_stats(&tr);
    testing_want_equal(t, st.mallocs, 2);  // a realloc counts as a malloc and a free
    testing_want_equal(t, st.frees, 1);
    testing_want_equal(t, st.alloc, (uint64_t)s.cap);

    // After freeing, no bytes are live, but the totals remain.
    mem_delete_slice(&a, s);
    st = mem_tracker_stats(&tr);
    testing_want_equal(t, st.alloc, 0);
    testing_want_equal(t, st.mallocs - st.frees, 0);
    // 8 bytes at first, then cap - 8 more when the slice grew.
    testing_want_equal(t, st.total_alloc, (uint64_t)s.cap);
}

static const testing_test tests[] = {
    {"values", example_values},
    {"slices", example_slices},
    {"allocator", example_allocator},
    {"arena", example_arena},
    {"stack_allocator", example_stack_allocator},
    {"tracker", example_tracker},
};

const testing_suite mem_examples = {"mem_examples", tests, so_countof(tests)};
