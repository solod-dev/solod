#include "so/strconv/strconv.h"
#include "so/testing/testing.h"

// Test vectors come from Go's strconv (see gen/strconv).

typedef struct {
    so_string s;
    so_int base, bit_size;
    int64_t i;
    so_error* ierr;
    uint64_t u;
    so_error* uerr;
} parse_case;
static const parse_case parse_cases[] = {
#include "so/strconv/testdata/parse.inc"
};

typedef struct {
    so_string s;
    int64_t i64;
    so_error* err64;
    int64_t i32;
    so_error* err32;
} atoi_case;
static const atoi_case atoi_cases[] = {
#include "so/strconv/testdata/atoi.inc"
};

typedef struct {
    uint64_t u;
    so_int base;
    so_string i, s;
} format_case;
static const format_case format_cases[] = {
#include "so/strconv/testdata/format.inc"
};

// --- Booleans ---

static void test_parse_bool(testing_t* t) {
    static const struct {
        so_string s;
        bool want;
        so_error* err;
    } cases[] = {
        {so_str(""), false, &strconv_err_syntax},
        {so_str("asdf"), false, &strconv_err_syntax},
        {so_str("0"), false, NULL},
        {so_str("f"), false, NULL},
        {so_str("F"), false, NULL},
        {so_str("FALSE"), false, NULL},
        {so_str("false"), false, NULL},
        {so_str("False"), false, NULL},
        {so_str("fAlSe"), false, &strconv_err_syntax},
        {so_str("1"), true, NULL},
        {so_str("t"), true, NULL},
        {so_str("T"), true, NULL},
        {so_str("TRUE"), true, NULL},
        {so_str("true"), true, NULL},
        {so_str("True"), true, NULL},
        {so_str("tRuE"), false, &strconv_err_syntax},
        {so_str("true "), false, &strconv_err_syntax},
        {so_str("2"), false, &strconv_err_syntax},
    };
    for (so_int i = 0; i < so_countof(cases); i++) {
        testing_row(t, i);
        bool got = !cases[i].want;
        testing_want_equal(t, strconv_parse_bool(cases[i].s, &got), cases[i].err);
        testing_want_equal(t, got, cases[i].want);
        testing_want_equal(t, strconv_parse_bool(cases[i].s, NULL), cases[i].err);
    }
}

static void test_format_bool(testing_t* t) {
    testing_want_equal(t, strconv_format_bool(true), so_str("true"));
    testing_want_equal(t, strconv_format_bool(false), so_str("false"));

    so_byte buf[3 + strconv_max_bool_len * 2];
    so_bytes b = so_slice_from_array(so_bytes, buf);
    b = so_slice(b, 0, 3);
    memcpy(b.data, "x: ", 3);
    b = strconv_append_bool(b, true);
    b = strconv_append_bool(b, false);
    testing_want_equal(t, so_string_from_bytes(b), so_str("x: truefalse"));
    testing_want_panic(t, strconv_append_bool(b, true));
}

// --- Integer parsing ---

static void test_parse(testing_t* t) {
    for (so_int i = 0; i < so_countof(parse_cases); i++) {
        testing_row(t, i);
        const parse_case* c = &parse_cases[i];
        int64_t n = -42;
        testing_want_equal(t, strconv_parse_int(c->s, c->base, c->bit_size, &n), c->ierr);
        testing_want_equal(t, n, c->i);
        uint64_t u = 42;
        testing_want_equal(t, strconv_parse_uint(c->s, c->base, c->bit_size, &u), c->uerr);
        testing_want_equal(t, u, c->u);
        testing_want_equal(t, strconv_parse_int(c->s, c->base, c->bit_size, NULL), c->ierr);
        testing_want_equal(t, strconv_parse_uint(c->s, c->base, c->bit_size, NULL), c->uerr);
    }
}

// test_parse_int_size checks that bit size 0 means the size of so_int, using
// the vectors for the matching explicit size.
static void test_parse_int_size(testing_t* t) {
    so_int size = sizeof(so_int) * 8;
    for (so_int i = 0; i < so_countof(parse_cases); i++) {
        testing_row(t, i);
        const parse_case* c = &parse_cases[i];
        if (c->bit_size != size) continue;
        int64_t n;
        testing_want_equal(t, strconv_parse_int(c->s, c->base, 0, &n), c->ierr);
        testing_want_equal(t, n, c->i);
        uint64_t u;
        testing_want_equal(t, strconv_parse_uint(c->s, c->base, 0, &u), c->uerr);
        testing_want_equal(t, u, c->u);
    }
}

static void test_atoi(testing_t* t) {
    bool is64 = sizeof(so_int) == 8;
    for (so_int i = 0; i < so_countof(atoi_cases); i++) {
        testing_row(t, i);
        const atoi_case* c = &atoi_cases[i];
        so_int n = -42;
        testing_want_equal(t, strconv_atoi(c->s, &n), is64 ? c->err64 : c->err32);
        testing_want_equal(t, (int64_t)n, is64 ? c->i64 : c->i32);
        testing_want_equal(t, strconv_atoi(c->s, NULL), is64 ? c->err64 : c->err32);
    }
}

// --- Integer formatting ---

static void test_format(testing_t* t) {
    so_byte buf[strconv_max_int_base2_len];
    so_bytes dst = so_slice_from_array(so_bytes, buf);
    for (so_int i = 0; i < so_countof(format_cases); i++) {
        testing_row(t, i);
        const format_case* c = &format_cases[i];
        testing_want_equal(t, strconv_format_int(dst, (int64_t)c->u, c->base), c->i);
        testing_want_equal(t, strconv_format_uint(dst, c->u, c->base), c->s);
    }
}

static void test_append(testing_t* t) {
    so_byte buf[2 + strconv_max_int_base2_len];
    so_bytes dst = so_slice_from_array(so_bytes, buf);
    for (so_int i = 0; i < so_countof(format_cases); i++) {
        testing_row(t, i);
        const format_case* c = &format_cases[i];
        so_bytes b = strconv_append_int(so_slice(dst, 0, 2), (int64_t)c->u, c->base);
        testing_want_equal(t, b.len, 2 + c->i.len);
        testing_want_equal(t, so_string_slice(so_string_from_bytes(b), 2, b.len), c->i);
        b = strconv_append_uint(so_slice(dst, 0, 2), c->u, c->base);
        testing_want_equal(t, b.len, 2 + c->s.len);
        testing_want_equal(t, so_string_slice(so_string_from_bytes(b), 2, b.len), c->s);
    }
}

static void test_itoa(testing_t* t) {
    so_byte buf[strconv_max_int_base10_len];
    so_bytes dst = so_slice_from_array(so_bytes, buf);
    testing_want_equal(t, strconv_itoa(dst, 0), so_str("0"));
    testing_want_equal(t, strconv_itoa(dst, -12345), so_str("-12345"));
    testing_want_equal(t, strconv_itoa(dst, PTRDIFF_MAX), sizeof(so_int) == 8 ? so_str("9223372036854775807") : so_str("2147483647"));
    testing_want_equal(t, strconv_itoa(dst, PTRDIFF_MIN), sizeof(so_int) == 8 ? so_str("-9223372036854775808") : so_str("-2147483648"));
}

// test_max_len checks that the strconv_max_* buffers fit the longest values.
// The signed limits are loose in base 10 (INT64_MIN has 20 bytes).
static void test_max_len(testing_t* t) {
    static const struct {
        so_int base, int_len, uint_len;
    } cases[] = {
        {2, strconv_max_int_base2_len, strconv_max_uint_base2_len},
        {8, strconv_max_int_base8_len, strconv_max_uint_base8_len},
        {10, strconv_max_int_base10_len, strconv_max_uint_base10_len},
        {16, strconv_max_int_base16_len, strconv_max_uint_base16_len},
    };
    so_byte buf[strconv_max_int_base2_len];
    for (so_int i = 0; i < so_countof(cases); i++) {
        testing_row(t, i);
        // The capacity is exactly the maximum length.
        so_bytes dst = {buf, 0, cases[i].int_len};
        testing_want_true(t, strconv_format_int(dst, INT64_MIN, cases[i].base).len <= cases[i].int_len);
        dst = (so_bytes){buf, 0, cases[i].uint_len};
        testing_want_equal(t, strconv_format_uint(dst, UINT64_MAX, cases[i].base).len, cases[i].uint_len);
    }
}

static void test_format_panics(testing_t* t) {
    so_byte buf[strconv_max_int_base2_len];
    so_bytes dst = so_slice_from_array(so_bytes, buf);
    testing_want_panic(t, strconv_format_int(dst, 1, 0));
    testing_want_panic(t, strconv_format_int(dst, 1, 1));
    testing_want_panic(t, strconv_format_int(dst, 1, 37));
    testing_want_panic(t, strconv_format_uint(dst, 1, -1));
    testing_want_panic(t, strconv_append_uint(so_slice(dst, 0, 0), 1, 64));
    // Out of capacity.
    testing_want_panic(t, strconv_format_int(((so_bytes){buf, 0, 3}), -100, 10));
    testing_want_panic(t, strconv_append_uint(so_slice(dst, 0, dst.cap), 1, 10));
}

static const testing_test tests[] = {
    {"append", test_append},
    {"atoi", test_atoi},
    {"format_bool", test_format_bool},
    {"format_panics", test_format_panics},
    {"format", test_format},
    {"itoa", test_itoa},
    {"max_len", test_max_len},
    {"parse_bool", test_parse_bool},
    {"parse_int_size", test_parse_int_size},
    {"parse", test_parse},
};

const testing_suite strconv_tests = {"strconv", tests, so_countof(tests)};
