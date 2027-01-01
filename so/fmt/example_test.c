#include "so/fmt/fmt.h"
#include "so/bytes/bytes.h"
#include "so/testing/testing.h"

static void example_sprintf(testing_t* t) {
    // sprintf formats into a caller's buffer and returns a view of it.
    so_bytes buf = so_make_bytes(64);
    so_string name = so_str("Kim");
    int64_t age = 22;
    so_string s = fmt_sprintf(buf, "%s is %d years old.", name, age);
    testing_want_equal(t, s, so_str("Kim is 22 years old."));
}

static void example_fprintf(testing_t* t) {
    // fprintf writes to any io_writer.
    bytes_buffer b = bytes_new_buffer(&mem_system);
    io_writer w = bytes_buffer_as_writer(&b);
    so_error* err = fmt_fprintf(w, "%-6s|%6d|%06.2x|\n", "one", 1, 255u);
    testing_want_equal(t, err, NULL);
    err = fmt_fprintf(w, "%-6s|%6d|%6X|\n", "twelve", -12, 0xbeefu);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, bytes_buffer_string(&b), so_str("one   |     1|    ff|\n"
                                                          "twelve|   -12|  BEEF|\n"));
    bytes_buffer_free(&b);
}

static void example_println(testing_t* t) {
    // sprint and sprintln format each argument with %v. println always
    // separates arguments with spaces; print only between non-strings.
    so_bytes buf = so_make_bytes(64);
    const char* name = "Kim";
    int age = 22;
    testing_want_equal(t, fmt_sprintln(buf, name, "is", age), so_str("Kim is 22\n"));
    testing_want_equal(t, fmt_sprint(buf, name, " is ", age), so_str("Kim is 22"));
    testing_want_equal(t, fmt_sprint(buf, 1, 2, "!"), so_str("1 2!"));
}

static void example_verbs(testing_t* t) {
    so_bytes b = so_make_bytes(64);

    // Integers in different bases, and as characters.
    int n = 42;
    testing_want_equal(t, fmt_sprintf(b, "%d %b %o %O %x %X", n, n, n, n, n, n),
                       so_str("42 101010 52 0o52 2a 2A"));
    testing_want_equal(t, fmt_sprintf(b, "%#b %#o %#x", n, n, n), so_str("0b101010 052 0x2a"));
    so_rune r = 0x263A;
    testing_want_equal(t, fmt_sprintf(b, "%c %U %#U", r, r, r),
                       so_str("\xE2\x98\xBA U+263A U+263A '\xE2\x98\xBA'"));

    // Strings, plain and in hex; booleans; errors.
    const char* s = "hello";
    testing_want_equal(t, fmt_sprintf(b, "%s %.2s %x % X", s, s, s, s),
                       so_str("hello he 68656c6c6f 68 65 6C 6C 6F"));
    testing_want_equal(t, fmt_sprintf(b, "%t %v", fmt_bool(true), &io_eof), so_str("true EOF"));

    // Floats: shortest by default, or with a fixed precision.
    double f = 1234.5678;
    testing_want_equal(t, fmt_sprintf(b, "%v %.2f %e %G", f, f, f, f),
                       so_str("1234.5678 1234.57 1.234568e+03 1234.5678"));
    testing_want_equal(t, fmt_sprintf(b, "[%+08.3f] [%-8.1f] [%x]", -3.14159, 2.5, 1.0),
                       so_str("[-003.142] [2.5     ] [0x1p+00]"));

    // Width and precision from arguments, and explicit argument indexes.
    testing_want_equal(t, fmt_sprintf(b, "[%*.*d]", 8, 4, n), so_str("[    0042]"));
    testing_want_equal(t, fmt_sprintf(b, "%[2]d %[1]d %[2]x", 1, 255), so_str("255 1 ff"));
}

static void example_errors(testing_t* t) {
    // Formatting problems are reported in the output.
    so_bytes b = so_make_bytes(64);
    testing_want_equal(t, fmt_sprintf(b, "%d", "hi"), so_str("%!d(string=hi)"));
    testing_want_equal(t, fmt_sprintf(b, "hi%d"), so_str("hi%!d(MISSING)"));
    testing_want_equal(t, fmt_sprintf(b, "hi", "guy"), so_str("hi%!(EXTRA string=guy)"));
    testing_want_equal(t, fmt_sprintf(b, "%*d", "x", 1), so_str("%!(BADWIDTH)1"));
    testing_want_equal(t, fmt_sprintf(b, "%[3]d", 1), so_str("%!d(BADINDEX)"));
    testing_want_equal(t, fmt_sprintf(b, "%d %", 1), so_str("1 %!(NOVERB)"));
}

static const testing_test tests[] = {
    {"sprintf", example_sprintf},
    {"fprintf", example_fprintf},
    {"println", example_println},
    {"verbs", example_verbs},
    {"errors", example_errors},
};

const testing_suite fmt_examples = {"fmt_examples", tests, so_countof(tests)};
