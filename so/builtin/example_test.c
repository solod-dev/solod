#include "so/builtin/builtin.h"
#include "so/testing/testing.h"

static void example_strings(testing_t* t) {
    // Create a string from a string literal.
    so_string s = so_str("hello world");
    testing_want_equal(t, s.len, 11);

    // Create a string from a C string (a view, not a copy).
    const char* cstr = "hello";
    so_string hello = so_make_string(cstr);
    testing_want_equal(t, hello, so_str("hello"));

    // Copy a string into a NUL-terminated C string buffer.
    char buf[16];
    testing_want_true(t, so_string_cstr(hello, buf, so_countof(buf)));
    testing_want_equal(t, so_make_string(buf), so_str("hello"));

    // Take a substring (a view, not a copy).
    so_string world = so_string_slice(s, 6, 11);
    testing_want_equal(t, world, so_str("world"));

    // Compare strings.
    testing_want_true(t, so_string_eq(world, so_str("world")));

    // Get a byte by index.
    testing_want_equal(t, so_at(s, 4), 'o');
}

static void example_slices(testing_t* t) {
    // A slice viewing an array: len = cap = 5.
    so_byte arr[] = {1, 2, 3, 4, 5};
    so_bytes s = so_make_slice(so_bytes, arr);
    testing_want_equal(t, s.len, 5);

    // Get and set elements by index.
    so_at(s, 0) = 10;
    testing_want_equal(t, so_at(s, 0), 10);

    // Reslice: a view of s[1:3] that shares the same array.
    so_bytes mid = so_slice(s, 1, 3);
    testing_want_equal(t, mid.len, 2);
    testing_want_equal(t, mid.cap, 4);
    testing_want_equal(t, so_at(mid, 0), 2);

    // Append some elements to a slice. Built-ins never allocate,
    // so you can only append within the existing slice capacity.
    so_bytes empty = so_slice(s, 0, 0);
    so_bytes abc = so_append(empty, 'a', 'b', 'c');
    testing_want_equal(t, so_bytes_string(abc), so_str("abc"));

    // Append a whole string (or slice). Like so_append, so_extend
    // never allocates and panics if the slice is out of capacity.
    so_bytes abcde = so_extend(abc, so_str("de"));
    testing_want_equal(t, so_bytes_string(abcde), so_str("abcde"));
    testing_want_panic(t, so_append(abcde, 'f'));

    // Copy a string (or slice) into a slice. so_copy copies only as
    // many elements as fit and returns the count.
    so_bytes dst = so_make_bytes(2);
    so_int n = so_copy(dst, so_str("xyz"));
    testing_want_equal(t, n, 2);
    testing_want_equal(t, so_at(dst, 1), 'y');

    // Create an empty byte slice with stack capacity for appending.
    so_bytes buf = so_make_bytes_cap(0, 8);
    buf = so_extend(buf, so_str("hi"));
    testing_want_equal(t, so_bytes_string(buf), so_str("hi"));
}

// A package-level error, compared by identity.
static so_error err_negative = errors_new("negative number");

// half returns n/2 or an error if n is negative.
static so_error* half(so_int n, so_int* out) {
    if (n < 0) {
        return &err_negative;
    }
    *out = n / 2;
    return NULL;
}

static void example_errors(testing_t* t) {
    // NULL means success.
    so_int n = 0;
    so_error* err = half(10, &n);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, n, 5);

    // Errors are compared by pointer.
    err = half(-1, &n);
    testing_want_equal(t, err, &err_negative);
    testing_want_equal(t, so_make_string(err->msg), so_str("negative number"));
}

static const testing_test tests[] = {
    {"strings", example_strings},
    {"slices", example_slices},
    {"errors", example_errors},
};

const testing_suite builtin_examples = {"builtin_examples", tests, so_countof(tests)};
