#include "so/fmt/fmt.h"
#include "so/bytes/bytes.h"
#include "so/testing/testing.h"

typedef struct sprintf_case {
    const char* format;
    fmt_args args;
    so_string want;
} sprintf_case;

static const sprintf_case sprintf_cases[] = {
#include "so/fmt/testdata/sprintf.inc"
};

static void test_sprintf(testing_t* t) {
    so_bytes buf = so_make_bytes(4096);
    for (so_int i = 0; i < so_countof(sprintf_cases); i++) {
        testing_row(t, i);
        const sprintf_case* c = &sprintf_cases[i];
        so_string got = fmt_vsprintf(buf, c->format, c->args);
        testing_want_equal(t, got, c->want);
    }
}

// fprintf streams through a small internal buffer, so it must produce the
// same bytes as sprintf.
static void test_fprintf(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    bytes_buffer b = bytes_new_buffer(a);
    io_writer w = bytes_buffer_as_writer(&b);
    for (so_int i = 0; i < so_countof(sprintf_cases); i++) {
        testing_row(t, i);
        const sprintf_case* c = &sprintf_cases[i];
        bytes_buffer_reset(&b);
        testing_want_equal(t, fmt_vfprintf(w, c->format, c->args), NULL);
        testing_want_equal(t, bytes_buffer_string(&b), c->want);
    }
    bytes_buffer_free(&b);
}

typedef struct sprint_case {
    fmt_args args;
    so_string print;
    so_string println;
} sprint_case;

static const sprint_case sprint_cases[] = {
#include "so/fmt/testdata/sprint.inc"
};

static void test_sprint(testing_t* t) {
    so_bytes buf = so_make_bytes(256);
    for (so_int i = 0; i < so_countof(sprint_cases); i++) {
        testing_row(t, i);
        const sprint_case* c = &sprint_cases[i];
        testing_want_equal(t, fmt_vsprint(buf, c->args), c->print);
        testing_want_equal(t, fmt_vsprintln(buf, c->args), c->println);
    }
}

static void test_fprint(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    bytes_buffer b = bytes_new_buffer(a);
    io_writer w = bytes_buffer_as_writer(&b);
    for (so_int i = 0; i < so_countof(sprint_cases); i++) {
        testing_row(t, i);
        const sprint_case* c = &sprint_cases[i];
        bytes_buffer_reset(&b);
        testing_want_equal(t, fmt_vfprint(w, c->args), NULL);
        testing_want_equal(t, bytes_buffer_string(&b), c->print);
        bytes_buffer_reset(&b);
        testing_want_equal(t, fmt_vfprintln(w, c->args), NULL);
        testing_want_equal(t, bytes_buffer_string(&b), c->println);
    }
    bytes_buffer_free(&b);
}

static void test_sprint_args(testing_t* t) {
    so_bytes b = so_make_bytes(64);
    // An error is not a string, so print separates it from other values.
    fmt_arg e = fmt_err(&io_eof);
    testing_want_equal(t, fmt_sprint(b, e, e, fmt_int(1)), so_str("EOF EOF 1"));
    testing_want_equal(t, fmt_sprint(b, fmt_cstr("x"), e), so_str("xEOF"));
    testing_want_equal(t, fmt_sprintln(b, e, fmt_cstr("x")), so_str("EOF x\n"));
    // Pointers print as with %v.
    testing_want_equal(t, fmt_sprint(b, fmt_ptr((void*)0xbeef), fmt_ptr(NULL)), so_str("0xbeef <nil>"));
    // No arguments.
    testing_want_equal(t, fmt_sprint(b), so_str(""));
    testing_want_equal(t, fmt_sprintln(b), so_str("\n"));
    // Truncated to the buffer's capacity.
    so_bytes small = so_make_bytes_cap(0, 4);
    testing_want_equal(t, fmt_sprintln(small, fmt_int(12), fmt_int(34)), so_str("12 3"));
}

// count_writer counts the bytes written and checks that each is c.
typedef struct count_writer {
    so_int n;
    so_int writes;
    so_byte c;
    bool ok;
} count_writer;

static so_error* count_write(void* self, so_bytes p, so_int* n) {
    count_writer* w = self;
    for (so_int i = 0; i < p.len; i++) {
        w->ok = w->ok && p.data[i] == w->c;
    }
    w->n += p.len;
    w->writes++;
    *n = p.len;
    return NULL;
}

static void test_fprintf_long(testing_t* t) {
    // A width far larger than the internal buffer.
    count_writer cw = {.c = ' ', .ok = true};
    io_writer w = {&cw, count_write};
    so_error* err = fmt_fprintf(w, "%*s", fmt_int(1000000), fmt_cstr(" "));
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, cw.n, 1000000);
    testing_want_true(t, cw.ok);
    testing_want_true(t, cw.writes > 1);

    // So is a long literal text.
    so_byte text[1000];
    memset(text, 'a', sizeof(text) - 1);
    text[sizeof(text) - 1] = 0;
    cw = (count_writer){.c = 'a', .ok = true};
    err = fmt_fprintf(w, (const char*)text);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, cw.n, 999);
    testing_want_true(t, cw.ok);

    // And a long precision.
    cw = (count_writer){.c = '0', .ok = true};
    err = fmt_fprintf(w, "%.1000d", fmt_int(0));
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, cw.n, 1000);
    testing_want_true(t, cw.ok);

    // And a float precision far past the exact digits of a float64.
    mem_allocator* a = testing_allocator(t);
    bytes_buffer b = bytes_new_buffer(a);
    err = fmt_fprintf(bytes_buffer_as_writer(&b), "%.1000000e", fmt_float(1.5));
    testing_want_equal(t, err, NULL);
    so_string s = bytes_buffer_string(&b);
    testing_want_equal(t, s.len, 1000006);
    testing_want_equal(t, so_string_slice(s, 0, 3), so_str("1.5"));
    testing_want_equal(t, so_string_slice(s, s.len - 4, s.len), so_str("e+00"));
    so_int zeros = 0;
    while (s.data[3 + zeros] == '0') {
        zeros++;
    }
    testing_want_equal(t, zeros, 999999);
    bytes_buffer_free(&b);
}

static so_error err_test = errors_new("test error");

// fail_writer accepts limit bytes, then fails with err, or accepts fewer
// bytes than it is given if err is NULL.
typedef struct fail_writer {
    so_int limit;
    so_int n;
    so_int writes;
    so_error* err;
} fail_writer;

static so_error* fail_write(void* self, so_bytes p, so_int* n) {
    fail_writer* w = self;
    w->writes++;
    *n = p.len;
    if (w->n + p.len > w->limit) {
        *n = w->limit - w->n;
    }
    w->n += *n;
    if (*n < p.len) {
        return w->err;
    }
    return NULL;
}

static void test_fprintf_error(testing_t* t) {
    // A writer error is returned, and nothing is written after it.
    fail_writer fw = {.limit = 300, .err = &err_test};
    io_writer w = {&fw, fail_write};
    so_error* err = fmt_fprintf(w, "%1000d", fmt_int(1));
    testing_want_equal(t, err, &err_test);
    testing_want_equal(t, fw.n, 300);
    testing_want_equal(t, fw.writes, 2);

    // A short write without an error is io_err_short_write.
    fw = (fail_writer){.limit = 3};
    err = fmt_fprintf(w, "hello %s", fmt_cstr("world"));
    testing_want_equal(t, err, &io_err_short_write);
    testing_want_equal(t, fw.n, 3);
    testing_want_equal(t, fw.writes, 1);

    // Nothing to write, nothing written.
    fw = (fail_writer){.limit = 0, .err = &err_test};
    err = fmt_fprintf(w, "");
    testing_want_equal(t, err, NULL);
    err = fmt_fprintf(w, "%s", fmt_cstr(""));
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, fw.writes, 0);
}

static void test_sprintf_truncate(testing_t* t) {
    so_byte buf[8];
    so_string s = fmt_sprintf(so_make_slice(so_bytes, buf), "%s=%d", fmt_cstr("answer"), fmt_int(42));
    testing_want_equal(t, s, so_str("answer=4"));
    testing_want_true(t, s.data == buf);

    // Only the capacity matters, not the length.
    s = fmt_sprintf(((so_bytes){buf, 0, 4}), "%d", fmt_int(123456));
    testing_want_equal(t, s, so_str("1234"));
    s = fmt_sprintf(((so_bytes){buf, 8, 8}), "%d", fmt_int(7));
    testing_want_equal(t, s, so_str("7"));

    // An empty buffer gets nothing.
    s = fmt_sprintf((so_bytes){0}, "%d", fmt_int(7));
    testing_want_equal(t, s.len, 0);
}

static void test_args(testing_t* t) {
    so_bytes b = so_make_bytes(64);
    // The constructors and the variadic macros.
    testing_want_equal(t, fmt_sprintf(b, "plain"), so_str("plain"));
    testing_want_equal(t, fmt_sprintf(b, "%d %d", fmt_int(INT64_MIN), fmt_int(INT64_MAX)),
                       so_str("-9223372036854775808 9223372036854775807"));
    testing_want_equal(t, fmt_sprintf(b, "%d", fmt_uint(UINT64_MAX)), so_str("18446744073709551615"));
    testing_want_equal(t, fmt_sprintf(b, "%v|%t", fmt_bool(true), fmt_bool(false)),
                       so_str("true|false"));
    testing_want_equal(t, fmt_sprintf(b, "%s", fmt_str(so_str("hi"))), so_str("hi"));
    testing_want_equal(t, fmt_sprintf(b, "%s|%s", fmt_cstr("hi"), fmt_cstr("")), so_str("hi|"));
    testing_want_panic(t, fmt_cstr(NULL));

    // Arguments are evaluated once.
    int64_t i = 0;
    testing_want_equal(t, fmt_sprintf(b, "%d %d", fmt_int(i++), fmt_int(7)), so_str("0 7"));
    testing_want_equal(t, i, 1);

    // A list built by hand.
    fmt_arg list[] = {fmt_int(1), fmt_cstr("two")};
    fmt_args args = so_make_slice(fmt_args, list);
    testing_want_equal(t, fmt_vsprintf(b, "%d %s", args), so_str("1 two"));
    testing_want_equal(t, fmt_vsprintf(b, "%d", (fmt_args){0}), so_str("%!d(MISSING)"));
}

static void test_val(testing_t* t) {
    so_bytes b = so_make_bytes(128);

    // Signed and unsigned integer types.
    char c = 'A';
    signed char sc = -1;
    short sh = -2;
    int in = -3;
    long lo = -4;
    long long ll = -5;
    unsigned char uc = 1;
    unsigned short us = 2;
    unsigned int ui = 3;
    unsigned long ul = 4;
    unsigned long long ull = 5;
    testing_want_equal(t, fmt_sprintf(b, "%c %d %d %d %d %d", c, sc, sh, in, lo, ll), so_str("A -1 -2 -3 -4 -5"));
    testing_want_equal(t, fmt_sprintf(b, "%d %d %d %d %d", uc, us, ui, ul, ull), so_str("1 2 3 4 5"));

    // Bool, float, double, enum, const-qualified values.
    bool bt = true, bf = false;
    float fl = 1.5f;
    double db = 2.25;
    fmt_kind kind = fmt_kind_int;
    const int ci = 9;
    testing_want_equal(t, fmt_sprintf(b, "%v %v %v %v %d %d", bt, bf, fl, db, kind, ci),
                       so_str("true false 1.5 2.25 1 9"));

    // Strings, byte slices, C strings (literal, mutable array, const char*).
    so_string s = so_str("str");
    so_byte raw[] = {'b', 'y', 't', 'e', 's'};
    so_bytes bs = so_make_slice(so_bytes, raw);
    char mut[] = "mut";
    const char* cstr = "cstr";
    testing_want_equal(t, fmt_sprintf(b, "%s %s %s %s %s", s, bs, "lit", mut, cstr), so_str("str bytes lit mut cstr"));

    // Errors, void*/const void* pointers, and explicit fmt_arg pass-through.
    so_error* err = &err_test;
    so_error* nil_err = NULL;
    void* vp = (void*)(uintptr_t)0xbeef;
    const void* cvp = NULL;
    testing_want_equal(t, fmt_sprintf(b, "%v|%v|%p|%v|%p", err, nil_err, vp, cvp, fmt_ptr(&in)),
                       fmt_sprintf(so_make_bytes(128), "test error|<nil>|0xbeef|<nil>|%p", fmt_ptr(&in)));

    // Direct fmt_val and single evaluation.
    int i = 0;
    fmt_arg list[] = {fmt_val(i++), fmt_val("ok")};
    testing_want_equal(t, fmt_vsprintf(b, "%d %s", so_make_slice(fmt_args, list)), so_str("0 ok"));
    testing_want_equal(t, i, 1);
    testing_want_equal(t, fmt_sprintf(b, "%d %d", i++, 7), so_str("1 7"));
    testing_want_equal(t, i, 2);

    // Nested fmt_sprintf call.
    testing_want_equal(t, fmt_sprintf(b, "[%s]", fmt_sprintf(so_make_bytes(16), "%d", 42)), so_str("[42]"));

    // Maximum of 16 arguments.
    testing_want_equal(t,
                       fmt_sprintf(b, "%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d", 1, 2, 3, 4, 5, 6, 7, 8, 9, 10,
                                   11, 12, 13, 14, 15, 16),
                       so_str("1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16"));
}

static void test_error(testing_t* t) {
    so_bytes b = so_make_bytes(64);
    fmt_arg e = fmt_err(&err_test);
    testing_want_equal(t, fmt_sprintf(b, "%v", e), so_str("test error"));
    testing_want_equal(t, fmt_sprintf(b, "%s", e), so_str("test error"));
    testing_want_equal(t, fmt_sprintf(b, "%.4s", e), so_str("test"));
    testing_want_equal(t, fmt_sprintf(b, "%12v|", e), so_str("  test error|"));
    testing_want_equal(t, fmt_sprintf(b, "%-12s|", e), so_str("test error  |"));
    testing_want_equal(t, fmt_sprintf(b, "%x", e), so_str("74657374206572726f72"));
    testing_want_equal(t, fmt_sprintf(b, "% .2X", e), so_str("74 65"));
    testing_want_equal(t, fmt_sprintf(b, "%d", e), so_str("%!d(error=test error)"));
    testing_want_equal(t, fmt_sprintf(b, "%p", e), so_str("%!p(error=test error)"));
    testing_want_equal(t, fmt_sprintf(b, "", e), so_str("%!(EXTRA error=test error)"));

    // A NULL error is <nil>.
    fmt_arg nil = fmt_err(NULL);
    testing_want_equal(t, fmt_sprintf(b, "%v", nil), so_str("<nil>"));
    testing_want_equal(t, fmt_sprintf(b, "%6v|", nil), so_str(" <nil>|"));
    testing_want_equal(t, fmt_sprintf(b, "%s", nil), so_str("%!s(<nil>)"));
    testing_want_equal(t, fmt_sprintf(b, "%p", nil), so_str("%!p(<nil>)"));
    testing_want_equal(t, fmt_sprintf(b, "", nil, e), so_str("%!(EXTRA <nil>, error=test error)"));
    testing_want_equal(t, fmt_sprintf(b, "%*d", nil, fmt_int(1)), so_str("%!(BADWIDTH)1"));
    testing_want_equal(t, fmt_sprintf(b, "%*d", e, fmt_int(1)), so_str("%!(BADWIDTH)1"));
}

static void test_pointer(testing_t* t) {
    so_bytes b = so_make_bytes(64);
    fmt_arg p = fmt_ptr((const void*)(uintptr_t)0xbeef);
    testing_want_equal(t, fmt_sprintf(b, "%p", p), so_str("0xbeef"));
    testing_want_equal(t, fmt_sprintf(b, "%#p", p), so_str("beef"));
    testing_want_equal(t, fmt_sprintf(b, "%v", p), so_str("0xbeef"));
    testing_want_equal(t, fmt_sprintf(b, "%#v", p), so_str("0xbeef"));
    testing_want_equal(t, fmt_sprintf(b, "%10p|", p), so_str("    0xbeef|"));
    testing_want_equal(t, fmt_sprintf(b, "%-10p|", p), so_str("0xbeef    |"));
    testing_want_equal(t, fmt_sprintf(b, "%010p", p), so_str("0x000000beef"));
    testing_want_equal(t, fmt_sprintf(b, "%.8p", p), so_str("0x0000beef"));
    testing_want_equal(t, fmt_sprintf(b, "%d", p), so_str("48879"));
    testing_want_equal(t, fmt_sprintf(b, "%x", p), so_str("beef"));
    testing_want_equal(t, fmt_sprintf(b, "%#X", p), so_str("0XBEEF"));
    testing_want_equal(t, fmt_sprintf(b, "%o", p), so_str("137357"));
    testing_want_equal(t, fmt_sprintf(b, "%b", p), so_str("1011111011101111"));
    testing_want_equal(t, fmt_sprintf(b, "%s", p), so_str("%!s(pointer=0xbeef)"));
    testing_want_equal(t, fmt_sprintf(b, "%c", p), so_str("%!c(pointer=0xbeef)"));
    testing_want_equal(t, fmt_sprintf(b, "%U", p), so_str("%!U(pointer=0xbeef)"));
    testing_want_equal(t, fmt_sprintf(b, "%+q", p), so_str("%!q(pointer=+0xbeef)"));
    testing_want_equal(t, fmt_sprintf(b, "x", p), so_str("x%!(EXTRA pointer=0xbeef)"));
    testing_want_equal(t, fmt_sprintf(b, "%*d", p, fmt_int(1)), so_str("%!(BADWIDTH)1"));

    // NULL is <nil> with %v, and a zero address otherwise.
    fmt_arg nil = fmt_ptr(NULL);
    testing_want_equal(t, fmt_sprintf(b, "%v", nil), so_str("<nil>"));
    testing_want_equal(t, fmt_sprintf(b, "%-6v|", nil), so_str("<nil> |"));
    testing_want_equal(t, fmt_sprintf(b, "%p", nil), so_str("0x0"));
    testing_want_equal(t, fmt_sprintf(b, "%#p", nil), so_str("0"));
    testing_want_equal(t, fmt_sprintf(b, "%d", nil), so_str("0"));
    testing_want_equal(t, fmt_sprintf(b, "%s", nil), so_str("%!s(pointer=<nil>)"));
}

static void test_bad_kind(testing_t* t) {
    fmt_arg bad = {0};
    testing_want_panic(t, fmt_sprintf(so_make_bytes(8), "%v", bad));
}

static void test_printf(testing_t* t) {
    // Only check the result: the output goes to the standard output.
    testing_want_equal(t, fmt_printf(""), NULL);
    testing_want_equal(t, fmt_printf("%.0s", fmt_cstr("invisible")), NULL);
}

static void test_fprint_error(testing_t* t) {
    fail_writer fw = {.limit = 3, .err = &err_test};
    io_writer w = {&fw, fail_write};
    testing_want_equal(t, fmt_fprintln(w, fmt_int(12), fmt_int(34)), &err_test);
    testing_want_equal(t, fmt_fprint(w, fmt_int(12), fmt_int(34)), &err_test);
}

static void test_print(testing_t* t) {
    // Only check the result: the output goes to the standard output.
    testing_want_equal(t, fmt_print(), NULL);
    testing_want_equal(t, fmt_print(fmt_cstr("")), NULL);
    testing_want_equal(t, fmt_println(fmt_cstr("fmt_println: ok")), NULL);
}

static const testing_test tests[] = {
    {"sprintf", test_sprintf},
    {"fprintf", test_fprintf},
    {"fprintf_long", test_fprintf_long},
    {"fprintf_error", test_fprintf_error},
    {"sprintf_truncate", test_sprintf_truncate},
    {"args", test_args},
    {"val", test_val},
    {"error", test_error},
    {"pointer", test_pointer},
    {"bad_kind", test_bad_kind},
    {"printf", test_printf},
    {"sprint", test_sprint},
    {"fprint", test_fprint},
    {"sprint_args", test_sprint_args},
    {"fprint_error", test_fprint_error},
    {"print", test_print},
};

const testing_suite fmt_tests = {"fmt", tests, so_countof(tests)};
