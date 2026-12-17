#include "so/bufio/bufio.h"
#include "so/strings/strings.h"
#include "so/testing/testing.h"

static void example_reader(testing_t* t) {
    mem_allocator* a = &mem_system;
    strings_reader sr = strings_new_reader(so_str("Hello, world!\nThis is a bufio reader example."));
    bufio_reader r = bufio_new_reader(a, strings_reader_as_reader(&sr));

    // Read a line (the result is allocated, the caller owns it).
    so_string line;
    so_error* err = bufio_reader_read_string(&r, a, '\n', &line);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, line, so_str("Hello, world!\n"));
    mem_delete_string(a, line);

    // Peek at the next bytes without consuming them
    // (the view points into the reader's buffer).
    so_bytes next;
    err = bufio_reader_peek(&r, 4, &next);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, so_bytes_string(next), so_str("This"));

    // Read until the end of input.
    so_string rest;
    err = bufio_reader_read_string(&r, a, 0, &rest);
    testing_want_equal(t, err, &io_eof);
    testing_want_equal(t, rest, so_str("This is a bufio reader example."));
    mem_delete_string(a, rest);

    // Free the reader's buffer.
    bufio_reader_free(&r);
}

static void example_fixed_reader(testing_t* t) {
    // A fixed reader uses a buffer provided by the caller,
    // so it never allocates.
    so_byte buf[64];
    strings_reader sr = strings_new_reader(so_str("key=value\nother=thing\n"));
    bufio_reader r = bufio_fixed_reader(so_make_slice(so_bytes, buf), strings_reader_as_reader(&sr));

    // Read lines as views into the buffer. A view stays valid
    // only until the next read.
    so_bytes line;
    so_int count = 0;
    while (bufio_reader_read_slice(&r, '\n', &line) == NULL) {
        count++;
    }
    testing_want_equal(t, count, 2);

    // The reader does not own the buffer,
    // so there's no need to free it.
}

static const testing_test tests[] = {
    {"reader", example_reader},
    {"fixed_reader", example_fixed_reader},
};

const testing_suite bufio_examples = {"bufio_examples", tests, so_countof(tests)};
