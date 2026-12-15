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
};

const testing_suite mem_tests = {"mem", tests, so_countof(tests)};
