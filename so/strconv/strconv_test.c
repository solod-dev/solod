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

typedef struct {
    so_string s;
    uint64_t bits64;
    so_error* err64;
    uint32_t bits32;
    so_error* err32;
} atof_case;
static const atof_case atof_cases[] = {
#include "so/strconv/testdata/atof.inc"
};

// bits are the double bits for bit size 64 and the float bits for 32.
typedef struct {
    uint64_t bits;
    so_int bit_size;
    char fmt;
    so_int prec;
    so_string s;
} ftoa_case;
static const ftoa_case ftoa_cases[] = {
#include "so/strconv/testdata/ftoa.inc"
};

typedef struct {
    so_string s, quoted;
} quote_case;
static const quote_case quote_cases[] = {
#include "so/strconv/testdata/quote.inc"
};

static double from_bits64(uint64_t b) {
    double f;
    memcpy(&f, &b, sizeof(f));
    return f;
}

static float from_bits32(uint32_t b) {
    float f;
    memcpy(&f, &b, sizeof(f));
    return f;
}

static uint64_t bits64(double f) {
    uint64_t b;
    memcpy(&b, &f, sizeof(b));
    return b;
}

static uint32_t bits32(float f) {
    uint32_t b;
    memcpy(&b, &f, sizeof(b));
    return b;
}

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
    so_bytes b = so_make_slice(so_bytes, buf);
    b = so_slice(b, 0, 3);
    memcpy(b.data, "x: ", 3);
    b = strconv_append_bool(b, true);
    b = strconv_append_bool(b, false);
    testing_want_equal(t, so_bytes_string(b), so_str("x: truefalse"));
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
    so_bytes dst = so_make_slice(so_bytes, buf);
    for (so_int i = 0; i < so_countof(format_cases); i++) {
        testing_row(t, i);
        const format_case* c = &format_cases[i];
        testing_want_equal(t, strconv_format_int(dst, (int64_t)c->u, c->base), c->i);
        testing_want_equal(t, strconv_format_uint(dst, c->u, c->base), c->s);
    }
}

static void test_append(testing_t* t) {
    so_byte buf[2 + strconv_max_int_base2_len];
    so_bytes dst = so_make_slice(so_bytes, buf);
    for (so_int i = 0; i < so_countof(format_cases); i++) {
        testing_row(t, i);
        const format_case* c = &format_cases[i];
        so_bytes b = strconv_append_int(so_slice(dst, 0, 2), (int64_t)c->u, c->base);
        testing_want_equal(t, b.len, 2 + c->i.len);
        testing_want_equal(t, so_string_slice(so_bytes_string(b), 2, b.len), c->i);
        b = strconv_append_uint(so_slice(dst, 0, 2), c->u, c->base);
        testing_want_equal(t, b.len, 2 + c->s.len);
        testing_want_equal(t, so_string_slice(so_bytes_string(b), 2, b.len), c->s);
    }
}

static void test_itoa(testing_t* t) {
    so_byte buf[strconv_max_int_base10_len];
    so_bytes dst = so_make_slice(so_bytes, buf);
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
    so_bytes dst = so_make_slice(so_bytes, buf);
    testing_want_panic(t, strconv_format_int(dst, 1, 0));
    testing_want_panic(t, strconv_format_int(dst, 1, 1));
    testing_want_panic(t, strconv_format_int(dst, 1, 37));
    testing_want_panic(t, strconv_format_uint(dst, 1, -1));
    testing_want_panic(t, strconv_append_uint(so_slice(dst, 0, 0), 1, 64));
    // Out of capacity.
    testing_want_panic(t, strconv_format_int(((so_bytes){buf, 0, 3}), -100, 10));
    testing_want_panic(t, strconv_append_uint(so_slice(dst, 0, dst.cap), 1, 10));
}

// --- Floats ---

static void test_parse_float(testing_t* t) {
    for (so_int i = 0; i < so_countof(atof_cases); i++) {
        testing_row(t, i);
        const atof_case* c = &atof_cases[i];
        double f = -42;
        testing_want_equal(t, strconv_parse_float(c->s, 64, &f), c->err64);
        double want = from_bits64(c->bits64);
        if (want != want) {
            testing_want_true(t, f != f);  // NaN
        } else {
            testing_want_equal(t, bits64(f), c->bits64);
        }
        testing_want_equal(t, strconv_parse_float(c->s, 64, NULL), c->err64);

        f = -42;
        testing_want_equal(t, strconv_parse_float(c->s, 32, &f), c->err32);
        float want32 = from_bits32(c->bits32);
        if (want32 != want32) {
            testing_want_true(t, f != f);  // NaN
        } else {
            testing_want_equal(t, bits32((float)f), c->bits32);
            testing_want_equal(t, bits64(f), bits64(want32));  // exactly a float
        }
    }
}

static void test_format_float(testing_t* t) {
    so_byte buf[1200];
    so_bytes dst = so_make_slice(so_bytes, buf);
    for (so_int i = 0; i < so_countof(ftoa_cases); i++) {
        testing_row(t, i);
        const ftoa_case* c = &ftoa_cases[i];
        double f = c->bit_size == 32 ? from_bits32((uint32_t)c->bits) : from_bits64(c->bits);
        testing_want_equal(t, strconv_format_float(dst, f, c->fmt, c->prec, c->bit_size), c->s);

        so_bytes b = strconv_append_float(so_slice(dst, 0, 2), f, c->fmt, c->prec, c->bit_size);
        testing_want_equal(t, so_string_slice(so_bytes_string(b), 2, b.len), c->s);

        // The shortest 'e' and 'g' forms fit the strconv_max_float*_len buffers.
        if (c->prec < 0 && (c->fmt == 'e' || c->fmt == 'g')) {
            so_int max = c->bit_size == 32 ? strconv_max_float32_len : strconv_max_float64_len;
            testing_want_true(t, c->s.len <= max);
        }
    }
}

// test_float_roundtrip checks that the shortest form of pseudo-random bit
// patterns parses back to the same value.
static void test_float_roundtrip(testing_t* t) {
    so_byte buf[strconv_max_float64_len];
    so_bytes dst = so_make_slice(so_bytes, buf);
    uint64_t x = 0x9E3779B97F4A7C15u;
    for (int i = 0; i < 20000; i++) {
        // xorshift64
        x ^= x << 13;
        x ^= x >> 7;
        x ^= x << 17;
        testing_row(t, i);

        double f = from_bits64(x);
        if (f != f) continue;
        double g = 0;
        so_string s = strconv_format_float(dst, f, 'g', -1, 64);
        so_error* err = strconv_parse_float(s, 64, &g);
        testing_want_equal(t, err, (f - f != 0) ? &strconv_err_range : NULL);  // ±Inf
        testing_want_equal(t, bits64(g), x);

        float f32 = from_bits32((uint32_t)x);
        if (f32 != f32) continue;
        s = strconv_format_float(((so_bytes){buf, 0, strconv_max_float32_len}), f32, 'e', -1, 32);
        strconv_parse_float(s, 32, &g);
        testing_want_equal(t, bits32((float)g), (uint32_t)x);
    }
}

static void test_format_float_panics(testing_t* t) {
    so_byte buf[strconv_max_float64_len];
    so_bytes dst = so_make_slice(so_bytes, buf);
    testing_want_panic(t, strconv_format_float(dst, 1, 'g', -1, 0));
    testing_want_panic(t, strconv_format_float(dst, 1, 'g', -1, 16));
    // Out of capacity.
    testing_want_panic(t, strconv_format_float(((so_bytes){buf, 0, 3}), 1.5, 'e', -1, 64));
    testing_want_panic(t, strconv_format_float(dst, 1.5, 'f', 100, 64));
}

static void test_quote(testing_t* t) {
    so_byte buf[64];
    for (so_int i = 0; i < so_countof(quote_cases); i++) {
        testing_row(t, i);
        const quote_case* c = &quote_cases[i];
        testing_want_equal(t, strconv_quote(so_make_slice(so_bytes, buf), c->s), c->quoted);
        so_bytes b = strconv_append_quote((so_bytes){buf, 2, so_countof(buf)}, c->s);
        testing_want_equal(t, so_string_slice(so_bytes_string(b), 2, b.len), c->quoted);
    }
}

static void test_quote_max_len(testing_t* t) {
    // The longest escapes take 4 bytes for every byte of the input.
    so_string inputs[] = {so_str("\xff\xfe"), so_str("\x01\x7f"), so_str("\302\200\302\255")};
    so_byte buf[4 * 4 + 2];
    for (so_int i = 0; i < so_countof(inputs); i++) {
        testing_row(t, i);
        so_bytes dst = {buf, 0, 4 * inputs[i].len + 2};
        testing_want_true(t, strconv_quote(dst, inputs[i]).len <= dst.cap);
    }
    testing_want_panic(t, strconv_quote((so_bytes){buf, 0, 3}, so_str("ab")));
}

static void test_is_print(testing_t* t) {
    // Latin-1 matches Go.
    for (so_rune r = 0; r <= 0xFF; r++) {
        bool want = (0x20 <= r && r <= 0x7E) || (0xA1 <= r && r <= 0xFF && r != 0xAD);
        testing_want_equal(t, strconv_is_print(r), want);
    }
    testing_want_true(t, strconv_is_print(0x263A));
    testing_want_true(t, strconv_is_print(0x1F600));
    testing_want_true(t, !strconv_is_print(-1));
    testing_want_true(t, !strconv_is_print(0xD800));  // surrogate
    testing_want_true(t, !strconv_is_print(0x110000));

    // Unlike Go, all valid runes beyond Latin-1 are printable, so they are
    // not escaped.
    so_byte buf[32];
    testing_want_true(t, strconv_is_print(0x2028));
    testing_want_equal(t, strconv_quote(so_make_slice(so_bytes, buf), so_str("\u200b\u2028")),
                       so_str("\"\u200b\u2028\""));  // Go: "\u200b\u2028"
}

static const testing_test tests[] = {
    {"append", test_append},
    {"atoi", test_atoi},
    {"float_roundtrip", test_float_roundtrip},
    {"format_float_panics", test_format_float_panics},
    {"format_float", test_format_float},
    {"format_bool", test_format_bool},
    {"format_panics", test_format_panics},
    {"format", test_format},
    {"itoa", test_itoa},
    {"max_len", test_max_len},
    {"parse_bool", test_parse_bool},
    {"parse_float", test_parse_float},
    {"parse_int_size", test_parse_int_size},
    {"parse", test_parse},
    {"quote", test_quote},
    {"quote_max_len", test_quote_max_len},
    {"is_print", test_is_print},
};

const testing_suite strconv_tests = {"strconv", tests, so_countof(tests)};
