#include "so/strings/strings.h"
#include "so/testing/testing.h"

// The tests follow Go's builder_test.go, plus take and fixed builders.

// want_builder checks the builder's string and length.
static void want_builder(testing_t* t, const strings_builder* b, so_string want) {
    testing_want_equal(t, strings_builder_string(b), want);
    testing_want_equal(t, strings_builder_len(b), want.len);
    testing_want_true(t, strings_builder_cap(b) >= want.len);
}

static void test_write(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    strings_builder b = strings_new_builder(a);
    want_builder(t, &b, so_str(""));
    strings_builder_write_string(&b, so_str("hello"));
    want_builder(t, &b, so_str("hello"));
    strings_builder_write_byte(&b, ' ');
    want_builder(t, &b, so_str("hello "));
    strings_builder_write_string(&b, so_str("world"));
    want_builder(t, &b, so_str("hello world"));
    strings_builder_write_string(&b, so_str(""));
    want_builder(t, &b, so_str("hello world"));
    so_byte bang[] = {'!', '?'};
    strings_builder_write(&b, so_slice(so_slice_from_array(so_bytes, bang), 0, 1));
    want_builder(t, &b, so_str("hello world!"));
    strings_builder_free(&b);
    want_builder(t, &b, so_str(""));
    testing_want_equal(t, strings_builder_cap(&b), 0);

    // A freed builder can be reused.
    strings_builder_write_string(&b, so_str("again"));
    want_builder(t, &b, so_str("again"));
    strings_builder_free(&b);
}

static void test_reset(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    strings_builder b = strings_new_builder(a);
    strings_builder_write_string(&b, so_str("aaa"));
    so_int cap = strings_builder_cap(&b);
    strings_builder_reset(&b);
    want_builder(t, &b, so_str(""));
    testing_want_equal(t, strings_builder_cap(&b), cap);
    strings_builder_write_string(&b, so_str("bbb"));
    want_builder(t, &b, so_str("bbb"));
    strings_builder_free(&b);
}

static void test_grow(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_int sizes[] = {0, 1, 100, 1000, 10000, 100000};
    for (so_int i = 0; i < so_countof(sizes); i++) {
        testing_row(t, i);
        so_int n = sizes[i];
        strings_builder b = strings_new_builder(a);
        strings_builder_write_string(&b, so_str("x"));
        strings_builder_grow(&b, n);
        testing_want_true(t, strings_builder_cap(&b) >= 1 + n);
        // Writing n bytes after grow(n) doesn't reallocate.
        so_int cap = strings_builder_cap(&b);
        const so_byte* ptr = strings_builder_string(&b).data;
        for (so_int j = 0; j < n; j++) strings_builder_write_byte(&b, (so_byte)('a' + j % 26));
        testing_want_equal(t, strings_builder_cap(&b), cap);
        testing_want_true(t, strings_builder_string(&b).data == ptr);
        testing_want_equal(t, strings_builder_len(&b), 1 + n);
        strings_builder_free(&b);
    }
    strings_builder b = strings_new_builder(a);
    testing_want_panic(t, strings_builder_grow(&b, -1));
}

static void test_growth(testing_t* t) {
    // Many small writes: the content survives every reallocation.
    mem_allocator* a = testing_allocator(t);
    strings_builder b = strings_new_builder(a);
    for (so_int i = 0; i < 10000; i++) strings_builder_write_byte(&b, (so_byte)i);
    so_string s = strings_builder_string(&b);
    so_int bad = -1;
    for (so_int i = 0; i < s.len && bad < 0; i++) {
        if (s.data[i] != (so_byte)i) bad = i;
    }
    testing_want_equal(t, s.len, 10000);
    testing_want_equal(t, bad, -1);
    strings_builder_free(&b);
}

static void test_write_rune(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    strings_builder b = strings_new_builder(a);
    so_rune runes[] = {'a', 0x7F, 0x80, 0x263A, 0x10FFFF, -1, 0xD800, 0x110000};
    for (so_int i = 0; i < so_countof(runes); i++) strings_builder_write_rune(&b, runes[i]);
    // Invalid runes are written as U+FFFD.
    want_builder(t, &b, so_str("a\x7f\302\200\u263a\U0010ffff\ufffd\ufffd\ufffd"));
    strings_builder_free(&b);
}

static void test_take(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    strings_builder b = strings_new_builder(a);
    strings_builder_grow(&b, 100);
    strings_builder_write_string(&b, so_str("hello"));
    // take shrinks the buffer to the string, so mem_delete_string frees the
    // right size; the testing allocator checks it.
    so_string s = strings_builder_take(&b);
    testing_want_equal(t, s, so_str("hello"));
    want_builder(t, &b, so_str(""));
    testing_want_equal(t, strings_builder_cap(&b), 0);

    // The builder can be reused, and doesn't share memory with s.
    strings_builder_write_string(&b, so_str("world"));
    so_string s2 = strings_builder_take(&b);
    testing_want_equal(t, s, so_str("hello"));
    testing_want_equal(t, s2, so_str("world"));
    mem_delete_string(a, s);
    mem_delete_string(a, s2);

    // An empty builder gives an allocated empty string.
    s = strings_builder_take(&b);
    testing_want_equal(t, s, so_str(""));
    testing_want_true(t, s.data != NULL);
    mem_delete_string(a, s);
    strings_builder_write_string(&b, so_str("x"));
    strings_builder_reset(&b);
    s = strings_builder_take(&b);
    testing_want_equal(t, s, so_str(""));
    mem_delete_string(a, s);
}

static void test_fixed(testing_t* t) {
    so_byte arr[8];
    strings_builder b = strings_fixed_builder(so_slice_from_array(so_bytes, arr));
    want_builder(t, &b, so_str(""));
    testing_want_equal(t, strings_builder_cap(&b), 8);
    strings_builder_write_string(&b, so_str("abc"));
    strings_builder_write_rune(&b, 0x263A);
    strings_builder_write_byte(&b, 'd');
    strings_builder_write_rune(&b, 'e');  // the last byte; ASCII needs only one
    want_builder(t, &b, so_str("abc\u263ade"));
    testing_want_true(t, strings_builder_string(&b).data == arr);
    testing_want_panic(t, strings_builder_write_byte(&b, 'x'));

    strings_builder_reset(&b);
    strings_builder_grow(&b, 8);
    testing_want_panic(t, strings_builder_grow(&b, 9));
    testing_want_panic(t, strings_builder_write_string(&b, so_str("123456789")));
    testing_want_panic(t, strings_builder_take(&b));

    // free only resets a fixed builder; the buffer stays usable.
    strings_builder_write_string(&b, so_str("xy"));
    strings_builder_free(&b);
    want_builder(t, &b, so_str(""));
    testing_want_equal(t, strings_builder_cap(&b), 8);
    strings_builder_write_string(&b, so_str("12345678"));
    want_builder(t, &b, so_str("12345678"));

    // The zero value is a fixed builder with no buffer.
    strings_builder z = {0};
    want_builder(t, &z, so_str(""));
    testing_want_panic(t, strings_builder_write_byte(&z, 'x'));
    strings_builder_free(&z);
}

static void test_as_writer(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    strings_builder b = strings_new_builder(a);
    io_writer w = strings_builder_as_writer(&b);
    so_int n = -1;
    testing_want_equal(t, io_write_string(w, so_str("hello"), &n), NULL);
    testing_want_equal(t, n, 5);
    testing_want_equal(t, io_write_string(w, so_str(" world"), NULL), NULL);
    want_builder(t, &b, so_str("hello world"));
    strings_builder_free(&b);
}

static const testing_test tests[] = {
    {"write", test_write},
    {"reset", test_reset},
    {"grow", test_grow},
    {"growth", test_growth},
    {"write_rune", test_write_rune},
    {"take", test_take},
    {"fixed", test_fixed},
    {"as_writer", test_as_writer},
};

const testing_suite strings_builder_tests = {"strings_builder", tests, so_countof(tests)};
