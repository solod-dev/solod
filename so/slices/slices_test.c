#include "so/slices/slices.h"
#include "so/testing/testing.h"

so_define_slice(ints, int);
so_define_slice(f64s, double);
so_define_slice(f32s, float);
so_define_slice(i64s, int64_t);

// Test tables are ported from Go's slices_test.go.

static void test_equal(testing_t* t) {
    int a1[] = {1}, a3[] = {1, 2, 3}, b3[] = {1, 2, 3}, b4[] = {1, 2, 3, 4};
    ints nil = {0};
    ints empty = {a1, 0, 0};
    const struct {
        ints s1, s2;
        bool want;
    } tests[] = {
        {so_make_slice(ints, a1), nil, false},
        {empty, nil, true},
        {so_make_slice(ints, a3), so_make_slice(ints, b3), true},
        {so_make_slice(ints, a3), so_make_slice(ints, b4), false},
    };
    for (so_int i = 0; i < so_countof(tests); i++) {
        testing_row(t, i);
        testing_want_equal(t, slices_equal(tests[i].s1, tests[i].s2), tests[i].want);
        testing_want_equal(t, slices_equal(tests[i].s2, tests[i].s1), tests[i].want);
    }

    // Unequal in the middle.
    int c3[] = {1, 5, 3};
    testing_want_true(t, !slices_equal(so_make_slice(ints, a3), so_make_slice(ints, c3)));
}

static void test_equal_floats(testing_t* t) {
    double x[] = {1, 2, __builtin_nan("")}, y[] = {1, 2, __builtin_nan("")};
    f64s xs = so_make_slice(f64s, x), ys = so_make_slice(f64s, y);
    testing_want_true(t, slices_equal(((f64s){x, 2, 2}), ((f64s){y, 2, 2})));
    testing_want_true(t, !slices_equal(xs, ys));
    testing_want_true(t, !slices_equal(xs, xs));

    double z[] = {0.0}, nz[] = {-0.0};
    testing_want_true(t, slices_equal(so_make_slice(f64s, z), so_make_slice(f64s, nz)));

    float fx[] = {1, __builtin_nanf("")}, fz[] = {-0.0f};
    f32s fs = so_make_slice(f32s, fx);
    testing_want_true(t, !slices_equal(fs, fs));
    testing_want_true(t, slices_equal(((f32s){fx, 1, 1}), ((f32s){fx, 1, 1})));
    testing_want_true(t, slices_equal(((f32s){fz, 1, 1}), ((f32s){(float[]){0.0f}, 1, 1})));
}

static void test_index(testing_t* t) {
    int a3[] = {1, 2, 3}, a4[] = {1, 2, 2, 3}, b4[] = {1, 2, 3, 2};
    const struct {
        ints s;
        int v;
        so_int want;
    } tests[] = {
        {{0}, 0, -1},
        {{a3, 0, 0}, 0, -1},
        {so_make_slice(ints, a3), 2, 1},
        {so_make_slice(ints, a4), 2, 1},
        {so_make_slice(ints, b4), 2, 1},
    };
    for (so_int i = 0; i < so_countof(tests); i++) {
        testing_row(t, i);
        testing_want_equal(t, slices_index(tests[i].s, tests[i].v), tests[i].want);
        testing_want_equal(t, slices_contains(tests[i].s, tests[i].v), tests[i].want != -1);
    }
    testing_want_equal(t, slices_index(so_make_slice(ints, a3), 3), 2);
    testing_want_true(t, !slices_contains(so_make_slice(ints, a3), 4));
}

static void test_index_floats(testing_t* t) {
    double x[] = {1, __builtin_nan(""), -0.0, __builtin_inf()};
    f64s xs = so_make_slice(f64s, x);
    testing_want_equal(t, slices_index(xs, __builtin_nan("")), -1);
    testing_want_true(t, !slices_contains(xs, __builtin_nan("")));
    testing_want_equal(t, slices_index(xs, 0.0), 2);
    testing_want_equal(t, slices_index(xs, __builtin_inf()), 3);

    float f[] = {__builtin_nanf(""), 0.5f};
    f32s fs = so_make_slice(f32s, f);
    testing_want_equal(t, slices_index(fs, __builtin_nanf("")), -1);
    testing_want_equal(t, slices_index(fs, 0.5), 1);
}

static void test_types(testing_t* t) {
    so_string strs[] = {so_str("hi"), so_str("HI"), so_str(""), so_str("hi")};
    so_strings ss = so_make_slice(so_strings, strs);
    testing_want_equal(t, slices_index(ss, so_str("hi")), 0);
    testing_want_equal(t, slices_index(ss, so_str("")), 2);
    testing_want_true(t, !slices_contains(ss, so_str("Hi")));

    so_string other[] = {so_str("hi"), so_str("HI"), so_str(""), so_str("hi")};
    testing_want_true(t, slices_equal(ss, so_make_slice(so_strings, other)));
    other[3] = so_str("hi!");
    testing_want_true(t, !slices_equal(ss, so_make_slice(so_strings, other)));

    so_bytes b = so_string_bytes(so_str("hello"));
    testing_want_equal(t, slices_index(b, 'l'), 2);
    testing_want_true(t, slices_equal(b, so_string_bytes(so_str("hello"))));

    // v is converted to the element type.
    int64_t big[] = {INT64_MIN, -1, 5};
    i64s bs = so_make_slice(i64s, big);
    testing_want_equal(t, slices_index(bs, 5), 2);
    testing_want_equal(t, slices_index(bs, -1), 1);
    testing_want_equal(t, slices_index(bs, INT64_MIN), 0);
}

static void test_eval_once(testing_t* t) {
    int a[] = {3, 1, 2};
    ints ss[] = {so_make_slice(ints, a), so_make_slice(ints, a)};
    ints* p = ss;
    int v = 1;
    testing_want_equal(t, slices_index(*p++, v++), 1);
    testing_want_true(t, p == ss + 1);
    testing_want_equal(t, v, 2);
    p = ss;
    testing_want_true(t, slices_equal(*p++, *p++));
    testing_want_true(t, p == ss + 2);
}

// --- Allocating ---

static void test_clone(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    int vals[] = {1, 2, 3, 4};
    ints s = {vals, 3, so_countof(vals)};
    ints c = slices_clone(a, s);
    testing_want_true(t, c.data != vals);
    testing_want_equal(t, c.len, 3);
    testing_want_equal(t, c.cap, 3);
    testing_want_true(t, slices_equal(c, s));
    c.data[0] = 9;
    testing_want_equal(t, vals[0], 1);
    mem_delete_slice(a, c);

    // nil clones to nil, empty to empty.
    ints nil = {0};
    c = slices_clone(a, nil);
    testing_want_true(t, c.data == NULL);
    c = slices_clone(a, ((ints){vals, 0, 4}));
    testing_want_true(t, c.data != NULL);
    testing_want_equal(t, c.len, 0);
    mem_delete_slice(a, c);

    so_string strs[] = {so_str("a"), so_str("bc")};
    so_strings ss = slices_clone(a, so_make_slice(so_strings, strs));
    testing_want_true(t, slices_equal(ss, so_make_slice(so_strings, strs)));
    mem_delete_slice(a, ss);
}

static void test_append(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    ints s = {0};
    for (int i = 0; i < 1000; i++) {
        s = slices_append(a, s, i, -i);
    }
    testing_want_equal(t, s.len, 2000);
    testing_want_true(t, s.cap >= 2000);
    for (int i = 0; i < 1000; i++) {
        testing_row(t, i);
        if (!testing_want_equal(t, s.data[2 * i], i)) break;
        if (!testing_want_equal(t, s.data[2 * i + 1], -i)) break;
    }
    mem_delete_slice(a, s);

    // Values may refer to s even when it has to grow.
    s = (ints){0};
    s = slices_append(a, s, 7);
    for (int i = 0; i < 20; i++) {
        s = slices_append(a, s, s.data[s.len - 1] + 1);
    }
    s = slices_append(a, s, s.data[0], s.data[s.len - 1]);
    testing_want_equal(t, s.len, 23);
    testing_want_equal(t, s.data[20], 27);
    testing_want_equal(t, s.data[21], 7);
    testing_want_equal(t, s.data[22], 27);
    mem_delete_slice(a, s);

    // No allocation when s has room.
    int buf[4] = {1};
    ints b = {buf, 1, so_countof(buf)};
    b = slices_append(a, b, 2, 3);
    testing_want_true(t, b.data == buf);
    testing_want_equal(t, b.len, 3);
    testing_want_equal(t, buf[2], 3);
}

static void test_extend(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    int vals[] = {1, 2, 3};
    ints v = so_make_slice(ints, vals);
    ints s = {0};
    for (int i = 0; i < 100; i++) {
        s = slices_extend(a, s, v);
    }
    testing_want_equal(t, s.len, 300);
    testing_want_equal(t, s.data[0], 1);
    testing_want_equal(t, s.data[298], 2);
    testing_want_equal(t, s.data[299], 3);

    // Extending by an empty or nil slice changes nothing.
    ints old = s;
    s = slices_extend(a, s, ((ints){0}));
    testing_want_true(t, s.data == old.data && s.len == old.len);
    mem_delete_slice(a, s);

    // A string extends a byte slice.
    so_bytes b = {0};
    b = slices_extend(a, b, so_str("hello, "));
    b = slices_extend(a, b, so_str("world"));
    testing_want_equal(t, so_bytes_string(b), so_str("hello, world"));
    b = slices_append(a, b, '!');
    testing_want_equal(t, so_bytes_string(b), so_str("hello, world!"));
    mem_delete_slice(a, b);
}

static void test_alloc_eval_once(testing_t* t) {
    mem_allocator* allocs[] = {testing_allocator(t), testing_allocator(t)};
    mem_allocator** ap = allocs;
    int vals[] = {1, 2};
    ints ss[] = {so_make_slice(ints, vals), so_make_slice(ints, vals)};
    ints* p = ss;
    ints c = slices_clone(*ap++, *p++);
    testing_want_true(t, ap == allocs + 1 && p == ss + 1);
    int v = 3;
    c = slices_append(*ap++, c, v++);
    testing_want_true(t, ap == allocs + 2 && v == 4);
    ap = allocs;
    c = slices_extend(*ap++, c, *p++);
    testing_want_true(t, ap == allocs + 1 && p == ss + 2);
    testing_want_true(t, slices_equal(c, ((ints){(int[]){1, 2, 3, 1, 2}, 5, 5})));
    mem_delete_slice(allocs[0], c);
}

static const testing_test tests[] = {
    {"equal", test_equal},
    {"equal_floats", test_equal_floats},
    {"index", test_index},
    {"index_floats", test_index_floats},
    {"types", test_types},
    {"eval_once", test_eval_once},
    {"clone", test_clone},
    {"append", test_append},
    {"extend", test_extend},
    {"alloc_eval_once", test_alloc_eval_once},
};

const testing_suite slices_tests = {"slices", tests, so_countof(tests)};
