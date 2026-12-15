#include "so/mem/mem.h"
#include "so/strings/strings.h"
#include "so/testing/testing.h"

static void example_operations(testing_t* t) {
    so_string s = so_str("Hello, World");

    // Search a string.
    testing_want_true(t, strings_has_prefix(s, so_str("Hello")));
    testing_want_true(t, strings_contains(s, so_str("lo, W")));
    testing_want_equal(t, strings_index(s, so_str("World")), 7);
    testing_want_equal(t, strings_count(s, so_str("l")), 3);

    // Compare strings, ignoring case.
    testing_want_true(t, strings_equal_fold(s, so_str("hello, world")));

    // Trim a string (returns a view, no allocation).
    so_string trimmed = strings_trim_space(so_str("  hello  "));
    testing_want_equal(t, trimmed, so_str("hello"));

    // Cut a string around a separator (returns views, no allocation).
    so_string key, value;
    bool found = strings_cut(so_str("name=alice"), so_str("="), &key, &value);
    testing_want_true(t, found);
    testing_want_equal(t, key, so_str("name"));
    testing_want_equal(t, value, so_str("alice"));
}

static void example_iterators(testing_t* t) {
    // Split a string into parts (views, no allocation).
    strings_seq parts = strings_split_seq(so_str("a,b,c"), so_str(","));
    so_string part;
    so_int count = 0;
    // Iterate over the parts of a string (a/b/c).
    while (strings_seq_next(&parts, &part)) {
        count++;
    }
    testing_want_equal(t, count, 3);

    // Split a string into words around whitespace.
    strings_seq words = strings_fields_seq(so_str("  one two\tthree\n"));
    so_string word;
    strings_seq_next(&words, &word);
    testing_want_equal(t, word, so_str("one"));
    strings_seq_next(&words, &word);
    testing_want_equal(t, word, so_str("two"));

    // Iterate over the runes (Unicode code points) of a string.
    // i is the byte offset of the rune r.
    strings_rune_seq runes = strings_runes_seq(so_str("añb"));
    so_int i;
    so_rune r;
    strings_rune_seq_next(&runes, &i, &r);
    testing_want_equal(t, r, 'a');
    strings_rune_seq_next(&runes, &i, &r);
    testing_want_equal(t, r, 0xF1);  // ñ
    strings_rune_seq_next(&runes, &i, &r);
    testing_want_equal(t, r, 'b');
    testing_want_equal(t, i, 3);  // ñ takes 2 bytes
}

static void example_transform(testing_t* t) {
    // Functions that take an allocator return a new string.
    // The caller owns it and frees it with mem_delete_string.
    mem_allocator* a = &mem_system;

    so_string upper = strings_to_upper(a, so_str("hello"));
    testing_want_equal(t, upper, so_str("HELLO"));
    mem_delete_string(a, upper);

    so_string replaced = strings_replace_all(a, so_str("oink oink"), so_str("k"), so_str("ky"));
    testing_want_equal(t, replaced, so_str("oinky oinky"));
    mem_delete_string(a, replaced);

    so_string aelems[] = {so_str("foo"), so_str("bar"), so_str("baz")};
    so_strings elems = so_make_slice(so_strings, aelems);
    so_string joined = strings_join(a, elems, so_str(", "));
    testing_want_equal(t, joined, so_str("foo, bar, baz"));
    mem_delete_string(a, joined);
}

static void example_builder(testing_t* t) {
    // Create a builder that grows its buffer as needed.
    mem_allocator* a = &mem_system;
    strings_builder b = strings_new_builder(a);

    // Write strings, bytes and runes.
    strings_builder_write_string(&b, so_str("hello"));
    strings_builder_write_byte(&b, ' ');
    strings_builder_write_rune(&b, 0x4E16);  // 世
    strings_builder_write_rune(&b, 0x754C);  // 界

    // Take the result: the caller now owns the string,
    // and the builder is left empty.
    so_string s = strings_builder_take(&b);
    testing_want_equal(t, s, so_str("hello 世界"));
    mem_delete_string(a, s);

    // A fixed builder writes into an existing array and never allocates.
    so_byte abuf[16];
    strings_builder fb = strings_fixed_builder(so_make_slice(so_bytes, abuf));
    strings_builder_write_string(&fb, so_str("no allocs"));
    testing_want_equal(t, strings_builder_string(&fb), so_str("no allocs"));
}

static void example_reader(testing_t* t) {
    // Create a new reader for the string.
    strings_reader r = strings_new_reader(so_str("€100"));

    // Read a rune and its size in bytes.
    so_rune ch;
    so_int size;
    so_error* err = strings_reader_read_rune(&r, &ch, &size);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, ch, 0x20AC);  // €
    testing_want_equal(t, size, 3);

    // Read the remaining bytes.
    so_byte abuf[8];
    so_bytes buf = so_make_slice(so_bytes, abuf);
    so_int n = 0;
    err = strings_reader_read(&r, buf, &n);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, so_bytes_string(so_slice(buf, 0, n)), so_str("100"));

    // Nothing left to read.
    testing_want_equal(t, strings_reader_len(&r), 0);
    err = strings_reader_read(&r, buf, &n);
    testing_want_equal(t, err, &io_eof);

    // The reader does not allocate,
    // so there's no need to free it.
}

static const testing_test tests[] = {
    {"operations", example_operations},
    {"iterators", example_iterators},
    {"transform", example_transform},
    {"builder", example_builder},
    {"reader", example_reader},
};

const testing_suite strings_examples = {"strings_examples", tests, so_countof(tests)};
