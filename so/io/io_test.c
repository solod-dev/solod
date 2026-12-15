#include "so/io/io.h"
#include "so/testing/testing.h"

// count_writer records the writes it gets and accepts all of them.
typedef struct {
    so_int calls;
    so_bytes last;
} count_writer;

static so_error* count_write(void* self, so_bytes p, so_int* n) {
    count_writer* w = self;
    w->calls++;
    w->last = p;
    *n = p.len;
    return NULL;
}

// eof_reader is always at the end, but still checks that n is non-NULL.
static so_error* eof_read(void* self, so_bytes p, so_int* n) {
    *n = 0;
    return &io_eof;
}

static void test_reader_read(testing_t* t) {
    io_reader r = {.self = NULL, .read = eof_read};
    so_int n = -1;
    testing_want_equal(t, io_reader_read(r, (so_bytes){0}, &n), &io_eof);
    testing_want_equal(t, n, 0);
    testing_want_equal(t, io_reader_read(r, (so_bytes){0}, NULL), &io_eof);
}

static void test_write_string(testing_t* t) {
    count_writer cw = {0};
    io_writer w = {.self = &cw, .write = count_write};
    so_string s = so_str("hello");
    so_int n = -1;
    testing_want_equal(t, io_write_string(w, s, &n), NULL);
    testing_want_equal(t, n, 5);
    testing_want_equal(t, cw.calls, 1);
    testing_want_true(t, cw.last.data == s.data);
    testing_want_equal(t, cw.last.len, 5);

    so_byte buf[] = {'a', 'b'};
    testing_want_equal(t, io_writer_write(w, so_make_slice(so_bytes, buf), NULL), NULL);
    testing_want_equal(t, cw.calls, 2);
    testing_want_equal(t, cw.last.len, 2);
}

static const testing_test tests[] = {
    {"reader_read", test_reader_read},
    {"write_string", test_write_string},
};

const testing_suite io_tests = {"io", tests, so_countof(tests)};
