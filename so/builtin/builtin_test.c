#include "so/testing/testing.h"

static void test_string(testing_t* t) {
    so_string s = so_str("héllo");
    testing_want_equal(t, s.len, 6);
    testing_want_equal(t, so_str("a\0b").len, 3);
    testing_want_equal(t, so_make_string("héllo"), s);
    testing_want_equal(t, so_string_slice(s, 3, 6), so_str("llo"));
    testing_want_equal(t, so_string_slice(s, 6, 6), so_str(""));
    testing_want_true(t, so_string_slice((so_string){0}, 0, 0).data == NULL);
    testing_want_true(t, so_string_eq(so_str(""), so_make_string("")));
    testing_want_true(t, !so_string_eq(so_str("ab"), so_str("ac")));
    testing_want_panic(t, so_string_slice(s, 2, 7));
    testing_want_panic(t, so_string_slice(s, 3, 2));
    so_bytes b = so_string_bytes(s);
    testing_want_equal(t, b.len, 6);
    testing_want_equal(t, b.data[0], 'h');
    testing_want_equal(t, b.data[5], 'o');
}

static void test_string_cstr(testing_t* t) {
    so_string s = so_str("héllo");
    char buf[8];

    // Normal copy and exact fit.
    testing_want_true(t, so_string_cstr(s, buf, so_countof(buf)));
    testing_want_equal(t, so_make_string(buf), s);
    testing_want_equal(t, buf[6], '\0');

    testing_want_true(t, so_string_cstr(s, buf, 7));
    testing_want_equal(t, so_make_string(buf), s);

    // Empty and nil strings.
    char tiny[1] = {'x'};
    testing_want_true(t, so_string_cstr(so_str(""), tiny, so_countof(tiny)));
    testing_want_equal(t, tiny[0], '\0');
    tiny[0] = 'x';
    testing_want_true(t, so_string_cstr((so_string){0}, tiny, so_countof(tiny)));
    testing_want_equal(t, tiny[0], '\0');

    // Too small: leaves buffer untouched.
    buf[0] = 'z';
    testing_want_true(t, !so_string_cstr(s, buf, 6));
    testing_want_true(t, !so_string_cstr(so_str(""), buf, 0));
    testing_want_true(t, !so_string_cstr(so_str(""), buf, -1));
    testing_want_equal(t, buf[0], 'z');

    // Embedded NUL byte: rejected without modifying buffer.
    testing_want_true(t, !so_string_cstr(so_str("a\0b"), buf, so_countof(buf)));
    testing_want_true(t, !so_string_cstr(so_str("\0"), buf, so_countof(buf)));
    testing_want_equal(t, buf[0], 'z');
}

static void test_countof(testing_t* t) {
    int a[7];
    so_byte b[] = "abc";
    testing_want_equal(t, so_countof(a), 7);
    testing_want_equal(t, so_countof(b), 4);
}

static void test_slice(testing_t* t) {
    so_byte buf[] = {'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h'};
    so_bytes s = so_make_slice(so_bytes, buf);
    testing_want_equal(t, s.len, 8);
    testing_want_equal(t, s.cap, 8);

    so_bytes sub = so_slice(s, 2, 5);
    testing_want_equal(t, so_bytes_string(sub), so_str("cde"));
    testing_want_equal(t, sub.cap, 6);

    // Reslicing up to capacity is allowed, like in Go.
    so_bytes empty = so_slice(s, 0, 0);
    testing_want_equal(t, so_bytes_string(so_slice(empty, 0, 8)), so_str("abcdefgh"));
    testing_want_panic(t, so_slice(s, 0, 9));
    testing_want_panic(t, so_slice(s, 5, 4));

    // A nil slice reslices to nil, like in Go.
    so_bytes nil = so_slice((so_bytes){0}, 0, 0);
    testing_want_true(t, nil.data == NULL && nil.len == 0 && nil.cap == 0);
}

static void test_make_bytes(testing_t* t) {
    so_bytes b = so_make_bytes(4);
    testing_want_equal(t, b.len, 4);
    testing_want_equal(t, b.cap, 4);
    testing_want_equal(t, so_bytes_string(b), so_str("\0\0\0\0"));
    so_copy(b, so_str("abcd"));
    testing_want_equal(t, so_bytes_string(b), so_str("abcd"));

    // Empty with capacity for appending.
    so_bytes e = so_make_bytes_cap(0, 4);
    testing_want_equal(t, e.len, 0);
    testing_want_equal(t, e.cap, 4);
    e = so_append(e, 'x', 'y');
    testing_want_equal(t, so_bytes_string(e), so_str("xy"));

    // Runtime length, evaluated once.
    so_int n = 2;
    so_bytes r = so_make_bytes_cap(n++, 4);
    testing_want_equal(t, n, 3);
    testing_want_equal(t, r.len, 2);
    testing_want_equal(t, r.cap, 4);
    testing_want_equal(t, so_bytes_string(r), so_str("\0\0"));

    // Safe inside a loop (reuses block-scoped stack storage).
    for (so_int i = 0; i < 64; i++) {
        so_bytes tmp = so_make_bytes(64);
        testing_want_equal(t, tmp.data[0], 0);
        so_at(tmp, 0) = (so_byte)i;
    }

    // Out-of-range length panics.
    testing_want_panic(t, so_make_bytes_cap(-1, 4));
    testing_want_panic(t, so_make_bytes_cap(5, 4));
}

static void test_at(testing_t* t) {
    so_byte buf[] = {'a', 'b', 'c'};
    so_bytes s = so_make_slice(so_bytes, buf);
    testing_want_equal(t, so_at(s, 0), 'a');
    testing_want_equal(t, so_at(s, 2), 'c');
    so_at(s, 1) = 'x';
    testing_want_equal(t, buf[1], 'x');
    so_at(s, 2) += 1;
    testing_want_equal(t, buf[2], 'd');
    testing_want_panic(t, so_at(s, 3));
    testing_want_panic(t, so_at(s, -1));

    // Checks against len, not cap.
    testing_want_panic(t, so_at(so_slice(s, 0, 1), 1));

    so_string str = so_str("héllo");
    testing_want_equal(t, so_at(str, 1), 0xc3);
    testing_want_equal(t, so_at(str, 5), 'o');
    testing_want_panic(t, so_at(str, 6));
    testing_want_panic(t, so_at((so_string){0}, 0));

    // Generic over any slice type.
    so_string strs[] = {so_str("x"), so_str("y")};
    so_strings ss = so_make_slice(so_strings, strs);
    testing_want_equal(t, so_at(ss, 1), so_str("y"));
}

static void test_append(testing_t* t) {
    so_byte buf[5];
    so_bytes s = {buf, 0, so_countof(buf)};
    s = so_append(s, 'a');
    s = so_append(s, 'b', 'c');
    testing_want_equal(t, so_bytes_string(s), so_str("abc"));
    s = so_extend(s, so_str("de"));
    testing_want_equal(t, so_bytes_string(s), so_str("abcde"));
    testing_want_panic(t, so_append(s, 'f'));
    testing_want_panic(t, so_extend(s, so_str("f")));
    s = so_extend(s, so_str(""));
    testing_want_equal(t, s.len, 5);

    // Generic over any slice type.
    so_string strs[2];
    so_strings ss = {strs, 0, so_countof(strs)};
    ss = so_append(ss, so_str("x"), so_str("y"));
    testing_want_equal(t, ss.len, 2);
    testing_want_equal(t, ss.data[1], so_str("y"));
}

static void test_copy(testing_t* t) {
    so_byte buf[5] = {0};
    so_bytes s = so_make_slice(so_bytes, buf);

    // From a string; dst is longer.
    testing_want_equal(t, so_copy(s, so_str("abc")), 3);
    testing_want_equal(t, so_bytes_string(s), so_str("abc\0\0"));

    // src is longer: copies only dst.len.
    so_bytes two = {buf, 2, so_countof(buf)};
    testing_want_equal(t, so_copy(two, so_str("xyz")), 2);
    testing_want_equal(t, so_bytes_string(s), so_str("xyc\0\0"));

    // Overlapping: shift right, then left.
    testing_want_equal(t, so_copy(so_slice(s, 1, 5), s), 4);
    testing_want_equal(t, so_bytes_string(s), so_str("xxyc\0"));
    testing_want_equal(t, so_copy(s, so_slice(s, 1, 5)), 4);
    testing_want_equal(t, so_bytes_string(s), so_str("xyc\0\0"));

    // Empty and nil slices copy nothing.
    so_bytes nil = {0};
    testing_want_equal(t, so_copy(nil, s), 0);
    testing_want_equal(t, so_copy(s, nil), 0);
    testing_want_equal(t, so_copy(s, so_str("")), 0);
    testing_want_equal(t, so_bytes_string(s), so_str("xyc\0\0"));

    // Generic over any slice type; counts elements, not bytes.
    so_string src[3] = {so_str("a"), so_str("b"), so_str("c")};
    so_string dst[2];
    testing_want_equal(t, so_copy(so_make_slice(so_strings, dst), so_make_slice(so_strings, src)), 2);
    testing_want_equal(t, dst[1], so_str("b"));

    // Arguments are evaluated exactly once.
    int n = 0;
    testing_want_equal(t, so_copy((n++, s), so_str("q")), 1);
    testing_want_equal(t, n, 1);
}

static void test_append_once(testing_t* t) {
    // Macro arguments are evaluated exactly once.
    so_byte buf[4];
    so_bytes s = {buf, 0, so_countof(buf)};
    int n = 0;
    s = so_append(s, (so_byte)(n++));
    testing_want_equal(t, n, 1);
    so_int lo = 0;
    s = so_slice(s, lo++, 1);
    testing_want_equal(t, lo, 1);
    so_int i = 0;
    so_at(s, i++) = 7;
    testing_want_equal(t, i, 1);
    testing_want_equal(t, buf[0], 7);
}

static so_error err_test = errors_new("test error");

static so_error* failing(bool fail) {
    return fail ? &err_test : NULL;
}

static void test_error(testing_t* t) {
    testing_want_equal(t, failing(false), NULL);
    testing_want_equal(t, failing(true), &err_test);
    testing_want_equal(t, so_make_string(failing(true)->msg), so_str("test error"));
}

static void test_panic(testing_t* t) {
    testing_want_panic(t, so_panic("boom"));
    testing_want_panic(t, ({ so_assert(1 + 1 == 3, "math"); 0; }));
}

static const testing_test tests[] = {
    {"string", test_string},
    {"string_cstr", test_string_cstr},
    {"countof", test_countof},
    {"slice", test_slice},
    {"make_bytes", test_make_bytes},
    {"at", test_at},
    {"append", test_append},
    {"copy", test_copy},
    {"append_once", test_append_once},
    {"error", test_error},
    {"panic", test_panic},
};

const testing_suite builtin_tests = {"builtin", tests, so_countof(tests)};
