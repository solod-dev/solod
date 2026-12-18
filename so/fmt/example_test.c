#include "so/fmt/fmt.h"
#include "so/bytes/bytes.h"
#include "so/testing/testing.h"

static void example_sprintf(testing_t* t) {
    // sprintf formats into a caller's buffer and returns a view of it.
    so_byte abuf[64];
    so_bytes buf = so_make_slice(so_bytes, abuf);
    so_string name = so_str("Kim");
    int64_t age = 22;
    so_string s = fmt_sprintf(buf, "%s is %d years old.", fmt_str(name), fmt_int(age));
    testing_want_equal(t, s, so_str("Kim is 22 years old."));
}

static void example_fprintf(testing_t* t) {
    // fprintf writes to any io_writer.
    bytes_buffer b = bytes_new_buffer(&mem_system);
    io_writer w = bytes_buffer_as_writer(&b);
    so_error* err = fmt_fprintf(w, "%-6s|%6d|%06.2x|\n", fmt_str(so_str("one")), fmt_int(1), fmt_uint(255));
    testing_want_equal(t, err, NULL);
    err = fmt_fprintf(w, "%-6s|%6d|%6X|\n", fmt_str(so_str("twelve")), fmt_int(-12), fmt_uint(0xbeef));
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, bytes_buffer_string(&b), so_str("one   |     1|    ff|\n"
                                                          "twelve|   -12|  BEEF|\n"));
    bytes_buffer_free(&b);
}

static void example_println(testing_t* t) {
    // sprint and sprintln format each argument with %v. println always
    // separates arguments with spaces; print only between non-strings.
    so_byte abuf[64];
    so_bytes buf = so_make_slice(so_bytes, abuf);
    fmt_arg name = fmt_str(so_str("Kim")), age = fmt_int(22);
    testing_want_equal(t, fmt_sprintln(buf, name, fmt_str(so_str("is")), age), so_str("Kim is 22\n"));
    testing_want_equal(t, fmt_sprint(buf, name, fmt_str(so_str(" is ")), age), so_str("Kim is 22"));
    testing_want_equal(t, fmt_sprint(buf, fmt_int(1), fmt_int(2), fmt_str(so_str("!"))), so_str("1 2!"));
}

static void example_verbs(testing_t* t) {
    so_byte buf[64];
    so_bytes b = so_make_slice(so_bytes, buf);

    // Integers in different bases, and as characters.
    fmt_arg n = fmt_int(42);
    testing_want_equal(t, fmt_sprintf(b, "%d %b %o %O %x %X", n, n, n, n, n, n),
                       so_str("42 101010 52 0o52 2a 2A"));
    testing_want_equal(t, fmt_sprintf(b, "%#b %#o %#x", n, n, n), so_str("0b101010 052 0x2a"));
    fmt_arg r = fmt_int(0x263A);
    testing_want_equal(t, fmt_sprintf(b, "%c %U %#U", r, r, r),
                       so_str("\xE2\x98\xBA U+263A U+263A '\xE2\x98\xBA'"));

    // Strings, plain and in hex; booleans; errors.
    fmt_arg s = fmt_str(so_str("hello"));
    testing_want_equal(t, fmt_sprintf(b, "%s %.2s %x % X", s, s, s, s),
                       so_str("hello he 68656c6c6f 68 65 6C 6C 6F"));
    testing_want_equal(t, fmt_sprintf(b, "%t %v", fmt_bool(true), fmt_err(&io_eof)),
                       so_str("true EOF"));

    // Floats: shortest by default, or with a fixed precision.
    fmt_arg f = fmt_float(1234.5678);
    testing_want_equal(t, fmt_sprintf(b, "%v %.2f %e %G", f, f, f, f),
                       so_str("1234.5678 1234.57 1.234568e+03 1234.5678"));
    testing_want_equal(t, fmt_sprintf(b, "[%+08.3f] [%-8.1f] [%x]", fmt_float(-3.14159), fmt_float(2.5), fmt_float(1.0)),
                       so_str("[-003.142] [2.5     ] [0x1p+00]"));

    // Width and precision from arguments, and explicit argument indexes.
    testing_want_equal(t, fmt_sprintf(b, "[%*.*d]", fmt_int(8), fmt_int(4), n), so_str("[    0042]"));
    testing_want_equal(t, fmt_sprintf(b, "%[2]d %[1]d %[2]x", fmt_int(1), fmt_int(255)),
                       so_str("255 1 ff"));
}

static void example_errors(testing_t* t) {
    // Formatting problems are reported in the output.
    so_byte buf[64];
    so_bytes b = so_make_slice(so_bytes, buf);
    testing_want_equal(t, fmt_sprintf(b, "%d", fmt_str(so_str("hi"))), so_str("%!d(string=hi)"));
    testing_want_equal(t, fmt_sprintf(b, "hi%d"), so_str("hi%!d(MISSING)"));
    testing_want_equal(t, fmt_sprintf(b, "hi", fmt_str(so_str("guy"))),
                       so_str("hi%!(EXTRA string=guy)"));
    testing_want_equal(t, fmt_sprintf(b, "%*d", fmt_str(so_str("x")), fmt_int(1)),
                       so_str("%!(BADWIDTH)1"));
    testing_want_equal(t, fmt_sprintf(b, "%[3]d", fmt_int(1)), so_str("%!d(BADINDEX)"));
    testing_want_equal(t, fmt_sprintf(b, "%d %", fmt_int(1)), so_str("1 %!(NOVERB)"));
}

static const testing_test tests[] = {
    {"sprintf", example_sprintf},
    {"fprintf", example_fprintf},
    {"println", example_println},
    {"verbs", example_verbs},
    {"errors", example_errors},
};

const testing_suite fmt_examples = {"fmt_examples", tests, so_countof(tests)};
