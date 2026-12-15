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

static const testing_test tests[] = {
    {"equal", test_equal},
    {"equal_floats", test_equal_floats},
    {"index", test_index},
    {"index_floats", test_index_floats},
    {"types", test_types},
    {"eval_once", test_eval_once},
};

const testing_suite slices_tests = {"slices", tests, so_countof(tests)};
