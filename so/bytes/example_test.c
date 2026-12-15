#include "so/bytes/bytes.h"
#include "so/mem/mem.h"
#include "so/testing/testing.h"

static void example_operations(testing_t* t) {
    // A byte slice viewing a string literal (read-only).
    so_bytes b = so_string_bytes(so_str("hello"));

    // Compare two byte slices.
    so_bytes hello = so_string_bytes(so_str("hello"));
    testing_want_true(t, bytes_equal(b, hello));

    // Check the prefix of a slice.
    so_bytes he = so_string_bytes(so_str("he"));
    testing_want_true(t, bytes_has_prefix(b, he));

    // Find a subslice in a slice.
    so_bytes el = so_string_bytes(so_str("el"));
    testing_want_true(t, bytes_contains(b, el));
    testing_want_equal(t, bytes_index(b, el), 1);

    // Trim a slice (returns a view, no allocation).
    so_bytes ell = bytes_trim(b, so_str("ho"));
    testing_want_equal(t, so_bytes_string(ell), so_str("ell"));

    // Replace a subslice in a slice (allocates a copy).
    mem_allocator* a = &mem_system;
    so_bytes old = so_string_bytes(so_str("ll"));
    so_bytes new = so_string_bytes(so_str("11"));
    so_bytes he11o = bytes_replace(a, b, old, new, -1);
    testing_want_equal(t, so_bytes_string(he11o), so_str("he11o"));
    mem_delete_slice(a, he11o);
}

static void example_buffer(testing_t* t) {
    // Create a new buffer.
    mem_allocator* a = &mem_system;
    bytes_buffer b = bytes_new_buffer(a);

    // Write some bytes to the buffer.
    so_bytes data = so_string_bytes(so_str("hello"));
    bytes_buffer_write(&b, data);
    bytes_buffer_write_byte(&b, ' ');

    // Write a string to the buffer.
    bytes_buffer_write_string(&b, so_str("world"));

    // Get the unread portion of the buffer as a string.
    so_string hello_world = bytes_buffer_string(&b);
    testing_want_equal(t, hello_world, so_str("hello world"));

    // Read some bytes from the buffer into a writable array.
    so_byte abuf[5] = {0};
    so_bytes buf = so_make_slice(so_bytes, abuf);
    so_error* err = bytes_buffer_read(&b, buf, NULL);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, so_bytes_string(buf), so_str("hello"));

    // Skip the space.
    bytes_buffer_next(&b, 1);

    // Get the unread portion of the buffer as a string.
    so_string world = bytes_buffer_string(&b);
    testing_want_equal(t, world, so_str("world"));

    // Free the allocated memory.
    bytes_buffer_free(&b);
}

static void example_reader(testing_t* t) {
    // Create a new reader for the byte slice.
    so_bytes data = so_string_bytes(so_str("hello world"));
    bytes_reader r = bytes_new_reader(data);

    // Read some bytes from the reader into a writable array.
    so_byte arr_buf[5] = {0};
    so_bytes buf = so_make_slice(so_bytes, arr_buf);
    so_error* err = bytes_reader_read(&r, buf, NULL);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, so_bytes_string(buf), so_str("hello"));

    // Skip the space.
    err = bytes_reader_seek(&r, 1, io_seek_current, NULL);
    testing_want_equal(t, err, NULL);

    // Count the remaining unread bytes.
    testing_want_equal(t, bytes_reader_len(&r), 5);

    // The reader does not allocate,
    // so there's no need to free it.
}

static const testing_test tests[] = {
    {"operations", example_operations},
    {"buffer", example_buffer},
    {"reader", example_reader},
};

const testing_suite bytes_examples = {"bytes_examples", tests, so_countof(tests)};
