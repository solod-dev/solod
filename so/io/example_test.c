#include "so/io/io.h"
#include "so/testing/testing.h"

// repeat_reader produces the same byte n times.
// Implements the io_reader interface.
typedef struct repeat_reader {
    so_byte c;
    so_int n;
} repeat_reader;

// repeat_reader_read implements io_reader.read.
static so_error* repeat_reader_read(void* self, so_bytes p, so_int* n) {
    repeat_reader* r = self;
    if (r->n == 0) {
        *n = 0;
        return &io_eof;
    }
    so_int count = p.len < r->n ? p.len : r->n;
    memset(p.data, r->c, (size_t)count);
    r->n -= count;
    // We will only call the reader through the io_reader_read
    // wrapper, which guarantees that n is not NULL.
    *n = count;
    return NULL;
}

static void example_reader(testing_t* t) {
    // Wrap a custom type in the io_reader interface.
    repeat_reader rr = {'z', 5};
    io_reader r = {.self = &rr, .read = repeat_reader_read};

    // Read first three bytes through the interface.
    so_byte abuf[3];
    so_bytes buf = so_make_slice(so_bytes, abuf);
    so_int n = 0;
    so_error* err = io_reader_read(r, buf, &n);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, so_bytes_string(so_slice(buf, 0, n)), so_str("zzz"));

    // Read the remaining two bytes.
    err = io_reader_read(r, buf, &n);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, so_bytes_string(so_slice(buf, 0, n)), so_str("zz"));

    // At the end of the input, read returns io_eof.
    err = io_reader_read(r, buf, &n);
    testing_want_equal(t, err, &io_eof);
    testing_want_equal(t, n, 0);
}

// counter is a writer that only counts the bytes written to it.
// Implements the io_writer interface.
typedef struct counter {
    so_int total;
} counter;

// counter_write implements io_writer.write.
static so_error* counter_write(void* self, so_bytes p, so_int* n) {
    counter* c = self;
    c->total += p.len;
    // We will only call the writer through the io_writer_write
    // wrapper, which guarantees that n is not NULL.
    *n = p.len;
    return NULL;
}

static void example_writer(testing_t* t) {
    // Wrap a custom type in the io_writer interface.
    counter c = {0};
    io_writer w = {.self = &c, .write = counter_write};

    // Write bytes through the interface (n may be NULL).
    so_error* err = io_writer_write(w, so_string_bytes(so_str("hello")), NULL);
    testing_want_equal(t, err, NULL);

    // Write a string.
    so_int n = 0;
    err = io_write_string(w, so_str(" world"), &n);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, n, 6);

    testing_want_equal(t, c.total, 11);
}

static void example_copy(testing_t* t) {
    repeat_reader rr = {'z', 100};
    io_reader r = {.self = &rr, .read = repeat_reader_read};
    counter c = {0};
    io_writer w = {.self = &c, .write = counter_write};

    // Copy everything from r to w.
    int64_t n = 0;
    so_error* err = io_copy(w, r, &n);
    testing_want_equal(t, err, NULL);  // NULL, not io_eof
    testing_want_equal(t, n, 100);
    testing_want_equal(t, c.total, 100);

    // Same, but staging the data through a small buffer of our own.
    rr.n = 100;
    so_byte abuf[16];
    err = io_copy_buffer(w, r, so_make_slice(so_bytes, abuf), &n);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, n, 100);
    testing_want_equal(t, c.total, 200);
}

static void example_read_full(testing_t* t) {
    repeat_reader rr = {'z', 6};
    io_reader r = {.self = &rr, .read = repeat_reader_read};

    // Read exactly four bytes.
    so_byte abuf[4];
    so_bytes buf = so_make_slice(so_bytes, abuf);
    so_int n = 0;
    so_error* err = io_read_full(r, buf, &n);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, so_bytes_string(buf), so_str("zzzz"));

    // Only two bytes are left, so the next read is unexpectedly short.
    err = io_read_full(r, buf, &n);
    testing_want_equal(t, err, &io_err_unexpected_eof);
    testing_want_equal(t, n, 2);

    // Nothing is left at all.
    err = io_read_full(r, buf, &n);
    testing_want_equal(t, err, &io_eof);
    testing_want_equal(t, n, 0);
}

static void example_limit_reader(testing_t* t) {
    repeat_reader rr = {'z', 100};
    io_reader r = {.self = &rr, .read = repeat_reader_read};

    // Limit reads from r to at most 10 bytes.
    io_limited_reader lr = io_limit_reader(r, 10);
    counter c = {0};
    io_writer w = {.self = &c, .write = counter_write};

    int64_t n = 0;
    so_error* err = io_copy(w, io_limited_reader_as_reader(&lr), &n);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, n, 10);
    testing_want_equal(t, lr.n, 0);
    testing_want_equal(t, rr.n, 90);
}

static const testing_test tests[] = {
    {"reader", example_reader},
    {"writer", example_writer},
    {"copy", example_copy},
    {"read_full", example_read_full},
    {"limit_reader", example_limit_reader},
};

const testing_suite io_examples = {"io_examples", tests, so_countof(tests)};
