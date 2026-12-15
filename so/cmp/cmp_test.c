#include "so/cmp/cmp.h"
#include "so/testing/testing.h"

// Test vectors come from Go's cmp (see gen/cmp): every pair of values
// from a corpus of edge cases, with the results of cmp.Compare and cmp.Less.

typedef struct {
    int64_t x, y;
    int cmp;
    bool less;
} int64_case;
static const int64_case int64_cases[] = {
#include "so/cmp/testdata/int64.inc"
};

typedef struct {
    uint64_t x, y;
    int cmp;
    bool less;
} uint64_case;
static const uint64_case uint64_cases[] = {
#include "so/cmp/testdata/uint64.inc"
};

typedef struct {
    double x, y;
    int cmp;
    bool less;
} float64_case;
static const float64_case float64_cases[] = {
#include "so/cmp/testdata/float64.inc"
};

typedef struct {
    float x, y;
    int cmp;
    bool less;
} float32_case;
static const float32_case float32_cases[] = {
#include "so/cmp/testdata/float32.inc"
};

typedef struct {
    so_string x, y;
    int cmp;
    bool less;
} string_case;
static const string_case string_cases[] = {
#include "so/cmp/testdata/string.inc"
};

static void test_int64(testing_t* t) {
    cmp_func f = cmp_func_for(int64_t);
    for (so_int i = 0; i < so_countof(int64_cases); i++) {
        testing_row(t, i);
        const int64_case* c = &int64_cases[i];
        testing_want_equal(t, cmp_compare(c->x, c->y), c->cmp);
        testing_want_equal(t, cmp_less(c->x, c->y), c->less);
        testing_want_equal(t, f(&c->x, &c->y), c->cmp);
    }
}

static void test_uint64(testing_t* t) {
    cmp_func f = cmp_func_for(uint64_t);
    for (so_int i = 0; i < so_countof(uint64_cases); i++) {
        testing_row(t, i);
        const uint64_case* c = &uint64_cases[i];
        testing_want_equal(t, cmp_compare(c->x, c->y), c->cmp);
        testing_want_equal(t, cmp_less(c->x, c->y), c->less);
        testing_want_equal(t, f(&c->x, &c->y), c->cmp);
    }
}

static void test_float64(testing_t* t) {
    cmp_func f = cmp_func_for(double);
    for (so_int i = 0; i < so_countof(float64_cases); i++) {
        testing_row(t, i);
        const float64_case* c = &float64_cases[i];
        testing_want_equal(t, cmp_compare(c->x, c->y), c->cmp);
        testing_want_equal(t, cmp_less(c->x, c->y), c->less);
        testing_want_equal(t, f(&c->x, &c->y), c->cmp);
    }
}

static void test_float32(testing_t* t) {
    cmp_func f = cmp_func_for(float);
    for (so_int i = 0; i < so_countof(float32_cases); i++) {
        testing_row(t, i);
        const float32_case* c = &float32_cases[i];
        testing_want_equal(t, cmp_compare(c->x, c->y), c->cmp);
        testing_want_equal(t, cmp_less(c->x, c->y), c->less);
        testing_want_equal(t, f(&c->x, &c->y), c->cmp);
    }
}

static void test_string(testing_t* t) {
    cmp_func f = cmp_func_for(so_string);
    for (so_int i = 0; i < so_countof(string_cases); i++) {
        testing_row(t, i);
        const string_case* c = &string_cases[i];
        testing_want_equal(t, cmp_compare(c->x, c->y), c->cmp);
        testing_want_equal(t, cmp_less(c->x, c->y), c->less);
        testing_want_equal(t, f(&c->x, &c->y), c->cmp);
    }
}

static void test_nil_string(testing_t* t) {
    // A zero so_string has a NULL data pointer.
    so_string nil = {0};
    testing_want_equal(t, cmp_compare(nil, so_str("")), 0);
    testing_want_equal(t, cmp_compare(nil, so_str("a")), -1);
    testing_want_equal(t, cmp_compare(so_str("a"), nil), 1);
}

// Each standard integer type compares with its own signedness and range.
#define check_int_type(t, T, lo, hi)                              \
    do {                                                          \
        testing_want_equal(t, cmp_compare((T)(lo), (T)(hi)), -1); \
        testing_want_equal(t, cmp_compare((T)(hi), (T)(lo)), 1);  \
        testing_want_equal(t, cmp_compare((T)(hi), (T)(hi)), 0);  \
        testing_want_equal(t, cmp_less((T)(lo), (T)(hi)), true);  \
    } while (0)

static void test_int_types(testing_t* t) {
    check_int_type(t, char, 0, 127);
    check_int_type(t, signed char, -128, 127);
    check_int_type(t, unsigned char, 0, 255);
    check_int_type(t, short, -32768, 32767);
    check_int_type(t, unsigned short, 0, 65535);
    check_int_type(t, int, -2147483647 - 1, 2147483647);
    check_int_type(t, unsigned int, 0, 4294967295u);
    check_int_type(t, long, -2147483647L - 1, 2147483647L);
    check_int_type(t, unsigned long, 0, 4294967295ul);
    check_int_type(t, long long, INT64_MIN, INT64_MAX);
    check_int_type(t, unsigned long long, 0, UINT64_MAX);
}

static void test_typedefs(testing_t* t) {
    // Typedefs map to one of the standard types, which differ by platform
    // (int64_t is long on some and long long on others).
    check_int_type(t, int8_t, INT8_MIN, INT8_MAX);
    check_int_type(t, int16_t, INT16_MIN, INT16_MAX);
    check_int_type(t, int32_t, INT32_MIN, INT32_MAX);
    check_int_type(t, int64_t, INT64_MIN, INT64_MAX);
    check_int_type(t, uint8_t, 0, UINT8_MAX);
    check_int_type(t, uint16_t, 0, UINT16_MAX);
    check_int_type(t, uint32_t, 0, UINT32_MAX);
    check_int_type(t, uint64_t, 0, UINT64_MAX);
    check_int_type(t, so_int, PTRDIFF_MIN, PTRDIFF_MAX);
    check_int_type(t, so_uint, 0, SIZE_MAX);
    check_int_type(t, so_byte, 0, 255);
    check_int_type(t, so_rune, -1, 0x10FFFF);
    check_int_type(t, intptr_t, INTPTR_MIN, INTPTR_MAX);
    check_int_type(t, uintptr_t, 0, UINTPTR_MAX);

    enum color { red,
                 green,
                 blue };
    enum color c = green;
    testing_want_equal(t, cmp_compare(c, blue), -1);
    testing_want_equal(t, cmp_compare(c, red), 1);
}

static void test_qualifiers(testing_t* t) {
    const int x = 1;
    volatile double y = 2.0;
    testing_want_equal(t, cmp_compare(x, 2), -1);
    testing_want_equal(t, cmp_compare(y, 1.0), 1);
    const so_int k = 3;
    testing_want_equal(t, cmp_func_for(const so_int)(&k, &k), 0);
    const so_string s = so_str("b");
    testing_want_equal(t, cmp_compare(s, so_str("a")), 1);
}

static void test_conversion(testing_t* t) {
    // y is converted to the type of x.
    so_int n = 5;
    testing_want_equal(t, cmp_compare(n, 0), 1);
    unsigned char b = 200;
    testing_want_equal(t, cmp_compare(b, 200), 0);
    double f = 0.5;
    testing_want_equal(t, cmp_compare(f, 1), -1);
}

static void test_eval_once(testing_t* t) {
    int i = 0;
    testing_want_equal(t, cmp_compare(i++, i++), -1);
    testing_want_equal(t, i, 2);
    testing_want_equal(t, cmp_less(i++, 0), false);
    testing_want_equal(t, i, 3);
}

static const testing_test tests[] = {
    {"int64", test_int64},
    {"uint64", test_uint64},
    {"float64", test_float64},
    {"float32", test_float32},
    {"string", test_string},
    {"nil_string", test_nil_string},
    {"int_types", test_int_types},
    {"typedefs", test_typedefs},
    {"qualifiers", test_qualifiers},
    {"conversion", test_conversion},
    {"eval_once", test_eval_once},
};

const testing_suite cmp_tests = {"cmp", tests, so_countof(tests)};
