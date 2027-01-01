#include "so/testing/testing.h"

typedef struct {
    int x;
    double y;
} point;

static void test_alloc(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_byte* p = mem_alloc(a, 100, 1);
    bool zeroed = true;
    for (int i = 0; i < 100; i++) zeroed = zeroed && p[i] == 0;
    testing_want_true(t, zeroed);
    mem_free(a, p, 100, 1);
    mem_free(a, NULL, 0, 1);
}

static void test_align(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    void* p = mem_alloc(a, 10, 64);
    testing_want_equal(t, (uintptr_t)p % 64, 0);
    p = mem_realloc(a, p, 10, 200, 64);
    testing_want_equal(t, (uintptr_t)p % 64, 0);
    mem_free(a, p, 200, 64);
}

static void test_realloc(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_byte* p = mem_realloc(a, NULL, 0, 4, 1);
    memcpy(p, "abcd", 4);
    p = mem_realloc(a, p, 4, 8, 1);
    testing_want_equal(t, ((so_string){p, 8}), so_str("abcd\0\0\0\0"));
    p = mem_realloc(a, p, 8, 2, 1);
    testing_want_equal(t, ((so_string){p, 2}), so_str("ab"));
    mem_free(a, p, 2, 1);
}

static void test_zero_size(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    void* p = mem_alloc(a, 0, 1);
    testing_want_true(t, p != NULL);
    p = mem_realloc(a, p, 0, 16, 1);
    p = mem_realloc(a, p, 16, 0, 1);
    mem_free(a, p, 0, 1);
}

static void test_new_delete(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    point* p = mem_new(a, point);
    testing_want_equal(t, p->x, 0);
    p->x = 42;
    mem_delete(a, p);
}

static void test_make_slice(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_bytes b = mem_make_slice(a, so_bytes, 3, 10);
    testing_want_equal(t, b.len, 3);
    testing_want_equal(t, b.cap, 10);
    testing_want_equal(t, so_bytes_string(b), so_str("\0\0\0"));
    b = so_append(b, 'x');
    testing_want_equal(t, b.len, 4);
    mem_delete_slice(a, b);

    so_strings ss = mem_make_slice(a, so_strings, 0, 0);
    ss = mem_grow_slice(a, ss, 2);
    ss = so_append(ss, so_str("a"), so_str("b"));
    testing_want_equal(t, ss.data[1], so_str("b"));
    mem_delete_slice(a, ss);
}

static void test_grow_slice(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_bytes s = {0};
    for (int i = 0; i < 100; i++) {
        s = mem_grow_slice(a, s, 1);
        s = so_append(s, (so_byte)('a' + i % 26));
    }
    testing_want_equal(t, s.len, 100);
    testing_want_true(t, s.cap >= 100);
    testing_want_equal(t, so_bytes_string(so_slice(s, 0, 3)), so_str("abc"));
    s = mem_grow_slice(a, s, s.cap);  // big jump
    testing_want_true(t, s.cap >= 2 * 100);
    mem_delete_slice(a, s);
}

static void test_system(testing_t* t) {
    mem_allocator* a = &mem_system;
    so_byte* p = mem_alloc(a, 16, 8);
    p[15] = 1;
    p = mem_realloc(a, p, 16, 32, 8);
    testing_want_equal(t, p[15], 1);
    mem_free(a, p, 32, 8);
}

// --- Arena ---

static void test_arena_alloc(testing_t* t) {
    _Alignas(16) so_byte buf[64];
    // Start the arena at an odd address: it aligns addresses, not offsets.
    mem_arena arena = mem_new_arena((so_bytes){buf + 1, 63, 63});
    mem_allocator a = mem_arena_as_allocator(&arena);

    so_byte* p1 = mem_alloc(&a, 3, 1);
    testing_want_true(t, p1 == buf + 1);
    testing_want_equal(t, arena.offset, 3);

    so_byte* p2 = mem_alloc(&a, 8, 8);
    testing_want_true(t, p2 == buf + 8);
    testing_want_equal(t, arena.offset, 15);

    so_byte* p3 = mem_alloc(&a, 1, 16);
    testing_want_true(t, p3 == buf + 16);
    testing_want_equal(t, arena.offset, 16);
}

static void test_arena_full(testing_t* t) {
    so_byte buf[16];
    mem_arena arena = mem_new_arena(so_make_slice(so_bytes, buf));
    mem_allocator a = mem_arena_as_allocator(&arena);
    // The raw allocator returns NULL; the helpers panic.
    testing_want_true(t, a.alloc(a.self, 17, 1) == NULL);
    testing_want_panic(t, mem_alloc(&a, 17, 1));
    testing_want_equal(t, arena.offset, 0);

    // Exactly full, then out of memory.
    testing_want_true(t, mem_alloc(&a, 16, 1) == buf);
    testing_want_true(t, a.alloc(a.self, 1, 1) == NULL);
    testing_want_equal(t, arena.offset, 16);

    // Alignment padding counts too.
    mem_arena_reset(&arena);
    mem_alloc(&a, 1, 1);
    testing_want_true(t, a.alloc(a.self, 15, 2) == NULL);
    testing_want_true(t, a.alloc(a.self, 14, 2) != NULL);
}

static void test_arena_realloc_last(testing_t* t) {
    mem_arena arena = mem_new_arena(so_make_bytes(64));
    mem_allocator a = mem_arena_as_allocator(&arena);
    mem_alloc(&a, 4, 1);
    so_byte* p = mem_alloc(&a, 8, 1);
    memset(p, 7, 8);

    // Grow in place; the new bytes are zeroed.
    so_byte* q = mem_realloc(&a, p, 8, 20, 1);
    testing_want_true(t, q == p);
    testing_want_equal(t, arena.offset, 24);
    testing_want_equal(t, q[7], 7);
    testing_want_equal(t, q[8], 0);

    // Shrink in place.
    q = mem_realloc(&a, q, 20, 2, 1);
    testing_want_true(t, q == p);
    testing_want_equal(t, arena.offset, 6);

    // Out of memory in place.
    testing_want_true(t, a.realloc(a.self, q, 2, 61, 1) == NULL);
    testing_want_true(t, a.realloc(a.self, q, 2, 60, 1) == q);
}

static void test_arena_realloc_older(testing_t* t) {
    so_byte buf[64];
    mem_arena arena = mem_new_arena(so_make_slice(so_bytes, buf));
    mem_allocator a = mem_arena_as_allocator(&arena);
    so_byte* p = mem_alloc(&a, 8, 1);
    memset(p, 7, 8);
    mem_alloc(&a, 8, 1);

    // Same size or shrink: stays in place.
    testing_want_true(t, mem_realloc(&a, p, 8, 8, 1) == p);
    testing_want_true(t, mem_realloc(&a, p, 8, 4, 1) == p);
    testing_want_equal(t, arena.offset, 16);

    // Grow: moves to the end, with the contents copied.
    so_byte* q = mem_realloc(&a, p, 8, 12, 1);
    testing_want_true(t, q == buf + 16);
    testing_want_equal(t, arena.offset, 28);
    testing_want_equal(t, q[7], 7);
    testing_want_equal(t, q[8], 0);

    // Out of memory.
    testing_want_true(t, a.realloc(a.self, p, 8, 37, 1) == NULL);
}

static void test_arena_free(testing_t* t) {
    mem_arena arena = mem_new_arena(so_make_bytes(64));
    mem_allocator a = mem_arena_as_allocator(&arena);
    so_byte* p1 = mem_alloc(&a, 8, 1);
    so_byte* p2 = mem_alloc(&a, 8, 1);

    // An older allocation: nothing happens.
    mem_free(&a, p1, 8, 1);
    testing_want_equal(t, arena.offset, 16);

    // The most recent allocation: its space is reclaimed, once.
    mem_free(&a, p2, 8, 1);
    testing_want_equal(t, arena.offset, 8);
    mem_free(&a, p2, 8, 1);
    testing_want_equal(t, arena.offset, 8);

    // Only one level: the allocation before it stays.
    mem_free(&a, p1, 8, 1);
    testing_want_equal(t, arena.offset, 8);

    // The reclaimed space is reused. Freeing the old block again does not
    // free the new one at the same address.
    testing_want_true(t, mem_alloc(&a, 4, 1) == p2);
    mem_free(&a, p2, 8, 1);
    testing_want_equal(t, arena.offset, 12);
}

static void test_arena_reset(testing_t* t) {
    so_byte buf[64];
    mem_arena arena = mem_new_arena(so_make_slice(so_bytes, buf));
    mem_allocator a = mem_arena_as_allocator(&arena);
    mem_alloc(&a, 10, 1);
    mem_alloc(&a, 10, 1);
    mem_arena_reset(&arena);
    testing_want_equal(t, arena.offset, 0);
    testing_want_true(t, mem_alloc(&a, 64, 1) == buf);
}

static void test_arena_rewind(testing_t* t) {
    mem_arena arena = mem_new_arena(so_make_bytes(64));
    mem_allocator a = mem_arena_as_allocator(&arena);
    so_byte* p = mem_alloc(&a, 8, 1);

    so_int mark = mem_arena_mark(&arena);
    testing_want_equal(t, mark, 8);
    so_byte* q = mem_alloc(&a, 8, 1);
    mem_alloc(&a, 8, 1);
    mem_arena_rewind(&arena, mark);
    testing_want_equal(t, arena.offset, 8);

    // A block allocated after the mark cannot be resized or freed.
    mem_free(&a, q, 8, 1);
    testing_want_equal(t, arena.offset, 8);
    testing_want_true(t, a.realloc(a.self, q, 8, 4, 1) == q);
    testing_want_equal(t, arena.offset, 8);
    testing_want_true(t, mem_alloc(&a, 4, 1) == q);

    // Rewinding with nothing allocated after the mark keeps the most
    // recent allocation freeable.
    mem_arena_reset(&arena);
    p = mem_alloc(&a, 8, 1);
    mark = mem_arena_mark(&arena);
    mem_arena_rewind(&arena, mark);
    mem_free(&a, p, 8, 1);
    testing_want_equal(t, arena.offset, 0);

    mem_alloc(&a, 8, 1);
    testing_want_panic(t, mem_arena_rewind(&arena, 9));
    testing_want_panic(t, mem_arena_rewind(&arena, -1));
}

// A slice that grows at the end of the arena stays in place and wastes
// no space.
static void test_arena_grow_slice(testing_t* t) {
    so_byte buf[1024];
    mem_arena arena = mem_new_arena(so_make_slice(so_bytes, buf));
    mem_allocator a = mem_arena_as_allocator(&arena);
    so_bytes s = {0};
    for (int i = 0; i < 300; i++) {
        s = mem_grow_slice(&a, s, 1);
        s = so_append(s, (so_byte)i);
        testing_want_true(t, s.data == buf);
        testing_want_equal(t, arena.offset, s.cap);
    }
    testing_want_equal(t, s.data[299], (so_byte)299);
    mem_delete_slice(&a, s);
    testing_want_equal(t, arena.offset, 0);
}

static void test_stack_allocator(testing_t* t) {
    mem_allocator a = mem_stack_allocator(64);
    so_bytes s = mem_make_slice(&a, so_bytes, 0, 8);
    s = so_extend(s, so_str("hello"));
    s = mem_grow_slice(&a, s, 16);
    s = so_extend(s, so_str(" world"));
    testing_want_equal(t, so_bytes_string(s), so_str("hello world"));

    // Out of memory behaves like mem_arena.
    testing_want_true(t, a.alloc(a.self, 65, 1) == NULL);
    testing_want_panic(t, mem_alloc(&a, 65, 1));

    // Each loop iteration gets a fresh arena (block-scoped compound literal).
    for (int i = 0; i < 4; i++) {
        mem_allocator loop_a = mem_stack_allocator(16);
        so_byte* p = mem_alloc(&loop_a, 16, 1);
        p[0] = (so_byte)i;
        testing_want_equal(t, p[0], (so_byte)i);
        testing_want_true(t, loop_a.alloc(loop_a.self, 1, 1) == NULL);
    }
}

static void test_invalid(testing_t* t) {
    mem_allocator* a = &mem_system;
    testing_want_panic(t, mem_alloc(a, -1, 1));
    testing_want_panic(t, mem_alloc(a, 1, 3));
    testing_want_panic(t, mem_alloc(NULL, 1, 1));
    testing_want_panic(t, mem_make_slice(a, so_bytes, 2, 1));
    testing_want_panic(t, mem_make_slice(a, so_strings, 0, PTRDIFF_MAX / 2));
}

// The test vectors come from Go's runtime.nextslicecap (see gen/mem),
// with a minimum capacity of 4.
static const struct {
    so_int cap, need, want;
} grow_cases[] = {
#if PTRDIFF_MAX == INT64_MAX
#include "so/mem/testdata/grow64.inc"
#else
#include "so/mem/testdata/grow32.inc"
#endif
};

static void test_grow_cap(testing_t* t) {
    for (so_int i = 0; i < so_countof(grow_cases); i++) {
        testing_row(t, i);
        so_int cap = grow_cases[i].cap, need = grow_cases[i].need;
        testing_want_equal(t, mem__grow_cap(cap, 0, need), grow_cases[i].want);
        testing_want_equal(t, mem__grow_cap(cap, cap, need - cap), grow_cases[i].want);
    }
}

static void test_grow_cap_overflow(testing_t* t) {
    testing_want_panic(t, mem__grow_cap(10, PTRDIFF_MAX - 1, 2));
    testing_want_equal(t, mem__grow_cap(10, PTRDIFF_MAX - 1, 1), PTRDIFF_MAX);
}

static void test_grow_sequence(testing_t* t) {
    // Appending one by one follows the formula: 4, 8, 16, ... 512, then 832.
    mem_allocator* a = testing_allocator(t);
    so_bytes b = {0};
    so_int caps[16], ncaps = 0, last = -1;
    for (int i = 0; i < 600; i++) {
        b = mem_grow_slice(a, b, 1);
        b = so_append(b, (so_byte)i);
        if (b.cap != last && ncaps < 16) caps[ncaps++] = last = b.cap;
    }
    so_int want[] = {4, 8, 16, 32, 64, 128, 256, 512, 832};
    testing_want_equal(t, ncaps, so_countof(want));
    for (so_int i = 0; i < ncaps && i < so_countof(want); i++) {
        testing_row(t, i);
        testing_want_equal(t, caps[i], want[i]);
    }
    for (int i = 0; i < 600; i++) {
        if (!testing_want_equal(t, b.data[i], (so_byte)i)) break;
    }
    mem_delete_slice(a, b);
}

// --- Tracker ---

static void test_tracker_alloc(testing_t* t) {
    mem_tracker tr = mem_new_tracker(testing_allocator(t));
    mem_allocator a = mem_tracker_as_allocator(&tr);
    void* p1 = mem_alloc(&a, 16, 8);
    void* p2 = mem_alloc(&a, 32, 8);
    mem_stats s = mem_tracker_stats(&tr);
    testing_want_equal(t, s.alloc, 48);
    testing_want_equal(t, s.total_alloc, 48);
    testing_want_equal(t, s.mallocs, 2);
    testing_want_equal(t, s.frees, 0);
    mem_free(&a, p1, 16, 8);
    mem_free(&a, p2, 32, 8);
}

static void test_tracker_alloc_error(testing_t* t) {
    mem_arena arena = mem_new_arena(so_make_bytes(16));
    mem_allocator aa = mem_arena_as_allocator(&arena);
    mem_tracker tr = mem_new_tracker(&aa);
    mem_allocator a = mem_tracker_as_allocator(&tr);
    // A failed allocation does not change the statistics.
    testing_want_true(t, a.alloc(a.self, 32, 8) == NULL);
    mem_stats s = mem_tracker_stats(&tr);
    testing_want_equal(t, s.alloc, 0);
    testing_want_equal(t, s.total_alloc, 0);
    testing_want_equal(t, s.mallocs, 0);
}

static void test_tracker_realloc_grow(testing_t* t) {
    mem_tracker tr = mem_new_tracker(testing_allocator(t));
    mem_allocator a = mem_tracker_as_allocator(&tr);
    void* p = mem_alloc(&a, 16, 8);
    p = mem_realloc(&a, p, 16, 32, 8);
    mem_stats s = mem_tracker_stats(&tr);
    testing_want_equal(t, s.alloc, 32);
    testing_want_equal(t, s.total_alloc, 32);
    testing_want_equal(t, s.mallocs, 2);
    testing_want_equal(t, s.frees, 1);
    mem_free(&a, p, 32, 8);
}

static void test_tracker_realloc_shrink(testing_t* t) {
    mem_tracker tr = mem_new_tracker(testing_allocator(t));
    mem_allocator a = mem_tracker_as_allocator(&tr);
    void* p = mem_alloc(&a, 32, 8);
    p = mem_realloc(&a, p, 32, 16, 8);
    mem_stats s = mem_tracker_stats(&tr);
    testing_want_equal(t, s.alloc, 16);
    testing_want_equal(t, s.total_alloc, 32);  // no increase
    testing_want_equal(t, s.mallocs, 2);
    testing_want_equal(t, s.frees, 1);
    mem_free(&a, p, 16, 8);
}

static void test_tracker_realloc_same_size(testing_t* t) {
    mem_tracker tr = mem_new_tracker(testing_allocator(t));
    mem_allocator a = mem_tracker_as_allocator(&tr);
    void* p = mem_alloc(&a, 16, 8);
    p = mem_realloc(&a, p, 16, 16, 8);
    mem_stats s = mem_tracker_stats(&tr);
    testing_want_equal(t, s.alloc, 16);
    testing_want_equal(t, s.total_alloc, 16);
    mem_free(&a, p, 16, 8);
}

static void test_tracker_realloc_error(testing_t* t) {
    mem_arena arena = mem_new_arena(so_make_bytes(32));
    mem_allocator aa = mem_arena_as_allocator(&arena);
    mem_tracker tr = mem_new_tracker(&aa);
    mem_allocator a = mem_tracker_as_allocator(&tr);
    void* p = mem_alloc(&a, 16, 8);
    // A failed reallocation does not change the statistics.
    testing_want_true(t, a.realloc(a.self, p, 16, 64, 8) == NULL);
    mem_stats s = mem_tracker_stats(&tr);
    testing_want_equal(t, s.alloc, 16);
    testing_want_equal(t, s.total_alloc, 16);
    testing_want_equal(t, s.mallocs, 1);
    testing_want_equal(t, s.frees, 0);
}

static void test_tracker_free(testing_t* t) {
    mem_tracker tr = mem_new_tracker(testing_allocator(t));
    mem_allocator a = mem_tracker_as_allocator(&tr);
    void* p = mem_alloc(&a, 16, 8);
    mem_free(&a, p, 16, 8);
    mem_stats s = mem_tracker_stats(&tr);
    testing_want_equal(t, s.alloc, 0);
    testing_want_equal(t, s.total_alloc, 16);
    testing_want_equal(t, s.mallocs, 1);
    testing_want_equal(t, s.frees, 1);
}

static void test_tracker_free_null(testing_t* t) {
    mem_tracker tr = mem_new_tracker(testing_allocator(t));
    mem_allocator a = mem_tracker_as_allocator(&tr);
    // Freeing NULL through the raw interface does not change the
    // statistics. Without this check the byte count wraps around.
    a.free(a.self, NULL, 16, 8);
    mem_stats s = mem_tracker_stats(&tr);
    testing_want_equal(t, s.alloc, 0);
    testing_want_equal(t, s.frees, 0);
}

static void test_tracker_lifecycle(testing_t* t) {
    mem_tracker tr = mem_new_tracker(testing_allocator(t));
    mem_allocator a = mem_tracker_as_allocator(&tr);

    // Alloc 16 bytes, then 32 bytes.
    void* p1 = mem_alloc(&a, 16, 8);
    void* p2 = mem_alloc(&a, 32, 8);
    mem_stats s = mem_tracker_stats(&tr);
    testing_want_equal(t, s.alloc, 48);
    testing_want_equal(t, s.total_alloc, 48);
    testing_want_equal(t, s.mallocs, 2);
    testing_want_equal(t, s.frees, 0);

    // Grow p1: 16 -> 64.
    p1 = mem_realloc(&a, p1, 16, 64, 8);
    s = mem_tracker_stats(&tr);
    testing_want_equal(t, s.alloc, 96);
    testing_want_equal(t, s.total_alloc, 96);
    testing_want_equal(t, s.mallocs, 3);
    testing_want_equal(t, s.frees, 1);

    // Shrink p2: 32 -> 8.
    p2 = mem_realloc(&a, p2, 32, 8, 8);
    s = mem_tracker_stats(&tr);
    testing_want_equal(t, s.alloc, 72);
    testing_want_equal(t, s.total_alloc, 96);
    testing_want_equal(t, s.mallocs, 4);
    testing_want_equal(t, s.frees, 2);

    // Free both.
    mem_free(&a, p1, 64, 8);
    mem_free(&a, p2, 8, 8);
    s = mem_tracker_stats(&tr);
    testing_want_equal(t, s.alloc, 0);
    testing_want_equal(t, s.total_alloc, 96);
    testing_want_equal(t, s.mallocs, 4);
    testing_want_equal(t, s.frees, 4);
}

static const testing_test tests[] = {
    {"grow_cap", test_grow_cap},
    {"grow_cap_overflow", test_grow_cap_overflow},
    {"grow_sequence", test_grow_sequence},
    {"alloc", test_alloc},
    {"align", test_align},
    {"realloc", test_realloc},
    {"zero_size", test_zero_size},
    {"new_delete", test_new_delete},
    {"make_slice", test_make_slice},
    {"grow_slice", test_grow_slice},
    {"system", test_system},
    {"invalid", test_invalid},
    {"arena_alloc", test_arena_alloc},
    {"arena_full", test_arena_full},
    {"arena_realloc_last", test_arena_realloc_last},
    {"arena_realloc_older", test_arena_realloc_older},
    {"arena_free", test_arena_free},
    {"arena_reset", test_arena_reset},
    {"arena_rewind", test_arena_rewind},
    {"arena_grow_slice", test_arena_grow_slice},
    {"stack_allocator", test_stack_allocator},
    {"tracker_alloc", test_tracker_alloc},
    {"tracker_alloc_error", test_tracker_alloc_error},
    {"tracker_realloc_grow", test_tracker_realloc_grow},
    {"tracker_realloc_shrink", test_tracker_realloc_shrink},
    {"tracker_realloc_same_size", test_tracker_realloc_same_size},
    {"tracker_realloc_error", test_tracker_realloc_error},
    {"tracker_free", test_tracker_free},
    {"tracker_free_null", test_tracker_free_null},
    {"tracker_lifecycle", test_tracker_lifecycle},
};

const testing_suite mem_tests = {"mem", tests, so_countof(tests)};
