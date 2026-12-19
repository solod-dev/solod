#include "so/strconv/strconv.h"
#include "so/testing/testing.h"

static void example_integers(testing_t* t) {
    // Parse a decimal integer.
    so_int n = 0;
    so_error* err = strconv_atoi(so_str("-42"), &n);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, n, -42);

    // Parse an integer in a given base (16) and bit size (64).
    int64_t i = 0;
    err = strconv_parse_int(so_str("ff"), 16, 64, &i);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, i, 255);

    // Base 0 infers the base from the prefix.
    err = strconv_parse_int(so_str("0b101"), 0, 64, &i);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, i, 5);

    // Parsing reports invalid input and overflow.
    err = strconv_atoi(so_str("12a"), &n);
    testing_want_equal(t, err, &strconv_err_syntax);
    err = strconv_parse_int(so_str("300"), 10, 8, &i);
    testing_want_equal(t, err, &strconv_err_range);

    // Format an integer into a buffer (no allocation).
    // strconv_max_* constants tell how big the buffer should be.
    so_byte abuf[strconv_max_int_base10_len];
    so_bytes buf = so_make_slice(so_bytes, abuf);
    so_string s = strconv_itoa(buf, -42);
    testing_want_equal(t, s, so_str("-42"));

    // Format an integer in a given base.
    s = strconv_format_int(buf, 255, 16);
    testing_want_equal(t, s, so_str("ff"));
}

static void example_append(testing_t* t) {
    // Append functions add to the end of a slice
    // and return the extended slice.
    so_byte abuf[32];
    so_bytes buf = so_make_slice(so_bytes, abuf);
    buf = so_slice(buf, 0, 0);  // len = 0, cap = 32
    buf = so_extend(buf, so_str("n="));
    buf = strconv_append_int(buf, 42, 10);
    buf = so_extend(buf, so_str(", ok="));
    buf = strconv_append_bool(buf, true);
    testing_want_equal(t, so_bytes_string(buf), so_str("n=42, ok=true"));
}

static void example_floats(testing_t* t) {
    // Parse a float.
    double f = 0;
    so_error* err = strconv_parse_float(so_str("3.25"), 64, &f);
    testing_want_equal(t, err, NULL);
    testing_want_true(t, f == 3.25);

    // Format a float with 2 digits after the decimal point.
    so_byte abuf[strconv_max_float64_len];
    so_bytes buf = so_make_slice(so_bytes, abuf);
    so_string s = strconv_format_float(buf, 3.14159, 'f', 2, 64);
    testing_want_equal(t, s, so_str("3.14"));

    // Precision -1 uses the fewest digits that parse back exactly.
    s = strconv_format_float(buf, 0.1, 'g', -1, 64);
    testing_want_equal(t, s, so_str("0.1"));

    // Format in scientific notation.
    s = strconv_format_float(buf, 1234.5678, 'e', 3, 64);
    testing_want_equal(t, s, so_str("1.235e+03"));
}

static void example_bools(testing_t* t) {
    // Parse a boolean (accepts 1, t, T, TRUE, true, True, and the like).
    bool b = false;
    so_error* err = strconv_parse_bool(so_str("true"), &b);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, b, true);

    // Format a boolean.
    testing_want_equal(t, strconv_format_bool(false), so_str("false"));
}

static void example_quote(testing_t* t) {
    // Quote a string as a Go string literal, escaping quotes, control
    // characters and invalid UTF-8.
    so_byte buf[64];
    so_string s = strconv_quote(so_make_slice(so_bytes, buf), so_str("say \"hi\"\n\xff"));
    testing_want_equal(t, s, so_str("\"say \\\"hi\\\"\\n\\xff\""));

    // Printable non-ASCII runes are kept as they are.
    s = strconv_quote(so_make_slice(so_bytes, buf), so_str("caf\u00e9"));
    testing_want_equal(t, s, so_str("\"caf\u00e9\""));
}

static const testing_test tests[] = {
    {"integers", example_integers},
    {"append", example_append},
    {"floats", example_floats},
    {"bools", example_bools},
    {"quote", example_quote},
};

const testing_suite strconv_examples = {"strconv_examples", tests, so_countof(tests)};
