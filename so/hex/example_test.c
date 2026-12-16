#include "so/hex/hex.h"
#include "so/testing/testing.h"

static void example_encode(testing_t* t) {
    // Encode into a caller's buffer, without allocating.
    so_string src = so_str("Hello Gopher!");
    so_byte buf[64];
    so_bytes dst = {buf, so_countof(buf), so_countof(buf)};
    so_int n = hex_encode(dst, so_string_bytes(src));
    testing_want_equal(t, so_bytes_string(so_slice(dst, 0, n)), so_str("48656c6c6f20476f7068657221"));
}

static void example_decode(testing_t* t) {
    so_string src = so_str("48656c6c6f20476f7068657221");
    so_byte buf[64];
    so_bytes dst = {buf, so_countof(buf), so_countof(buf)};
    so_int n = 0;
    so_error* err = hex_decode(dst, so_string_bytes(src), &n);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, so_bytes_string(so_slice(dst, 0, n)), so_str("Hello Gopher!"));

    // On malformed input, n is the number of bytes decoded before the error.
    err = hex_decode(dst, so_string_bytes(so_str("4865zz")), &n);
    testing_want_equal(t, err, &hex_err_invalid_byte);
    testing_want_equal(t, n, 2);
}

static void example_encode_to_string(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_string s = hex_encode_to_string(a, so_string_bytes(so_str("Hello")));
    testing_want_equal(t, s, so_str("48656c6c6f"));
    mem_delete_string(a, s);
}

static void example_decode_string(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_bytes b;
    so_error* err = hex_decode_string(a, so_str("DEADbeef"), &b);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, b.len, 4);
    testing_want_equal(t, b.data[0], 0xde);
    mem_delete_slice(a, b);

    // On error, nothing is allocated, so there is nothing to free.
    err = hex_decode_string(a, so_str("abc"), &b);
    testing_want_equal(t, err, &hex_err_length);
}

static const testing_test tests[] = {
    {"encode", example_encode},
    {"decode", example_decode},
    {"encode_to_string", example_encode_to_string},
    {"decode_string", example_decode_string},
};

const testing_suite hex_examples = {"hex_examples", tests, so_countof(tests)};
