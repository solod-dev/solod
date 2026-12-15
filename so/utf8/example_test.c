#include "so/testing/testing.h"
#include "so/utf8/utf8.h"

static void example_decode(testing_t* t) {
    so_string s = so_str("Hi, 世界");

    // A string's length is in bytes, not runes.
    testing_want_equal(t, s.len, 10);
    testing_want_equal(t, utf8_rune_count_in_string(s), 6);

    // Decode the runes one by one.
    so_int size = 0;
    so_rune r = utf8_decode_rune_in_string(s, &size);
    testing_want_equal(t, r, 'H');
    testing_want_equal(t, size, 1);

    so_string rest = so_string_slice(s, 4, s.len);
    r = utf8_decode_rune_in_string(rest, &size);
    testing_want_equal(t, r, 0x4E16);  // 世
    testing_want_equal(t, size, 3);

    // Decode the last rune.
    r = utf8_decode_last_rune_in_string(s, &size);
    testing_want_equal(t, r, 0x754C);  // 界
    testing_want_equal(t, size, 3);

    // Invalid UTF-8 decodes as utf8_rune_error with size 1.
    r = utf8_decode_rune_in_string(so_str("\xff"), &size);
    testing_want_equal(t, r, utf8_rune_error);
    testing_want_equal(t, size, 1);
}

static void example_encode(testing_t* t) {
    // Find out how many bytes a rune needs.
    so_rune euro = 0x20AC;  // €
    testing_want_equal(t, utf8_rune_len(euro), 3);

    // Encode a rune into a buffer of utf8_utf_max bytes.
    so_byte abuf[utf8_utf_max];
    so_bytes buf = so_make_slice(so_bytes, abuf);
    so_int n = utf8_encode_rune(buf, euro);
    testing_want_equal(t, so_bytes_string(so_slice(buf, 0, n)), so_str("€"));

    // Append runes to a slice with spare capacity.
    so_byte aout[8];
    so_bytes out = so_slice(so_make_slice(so_bytes, aout), 0, 0);  // len = 0, cap = 8
    out = utf8_append_rune(out, 'a');
    out = utf8_append_rune(out, euro);
    testing_want_equal(t, so_bytes_string(out), so_str("a€"));
}

static void example_validate(testing_t* t) {
    // Check that a string is valid UTF-8.
    testing_want_true(t, utf8_valid_string(so_str("Hi, 世界")));
    testing_want_true(t, !utf8_valid_string(so_str("Hi, \xff")));

    // Check that a rune can be encoded as UTF-8.
    testing_want_true(t, utf8_valid_rune('a'));
    testing_want_true(t, !utf8_valid_rune(0xD800));  // a surrogate half
}

static const testing_test tests[] = {
    {"decode", example_decode},
    {"encode", example_encode},
    {"validate", example_validate},
};

const testing_suite utf8_examples = {"utf8_examples", tests, so_countof(tests)};
