#include "so/io/io.h"
#include "so/testing/testing.h"

static so_error err_test = errors_new("test error");

// chunk_reader gives at most k bytes of s at one read. At the end it returns
// err (io_eof if NULL), together with the last bytes if with_data is set.
// If bad is non-zero, read reports bad bytes instead.
typedef struct {
    so_string s;
    so_int k;
    so_error* err;
    bool with_data;
    so_int bad;
} chunk_reader;

static so_error* chunk_read(void* self, so_bytes p, so_int* n) {
    chunk_reader* r = self;
    so_error* end = r->err != NULL ? r->err : &io_eof;
    if (r->bad != 0) {
        *n = r->bad;
        return NULL;
    }
    if (r->s.len == 0) {
        *n = 0;
        return end;
    }
    so_int m = p.len < r->k ? p.len : r->k;
    m = m < r->s.len ? m : r->s.len;
    memcpy(p.data, r->s.data, (size_t)m);
    r->s.data += m;
    r->s.len -= m;
    *n = m;
    return r->with_data && r->s.len == 0 ? end : NULL;
}

static io_reader chunk_reader_as_reader(chunk_reader* r) {
    return (io_reader){.self = r, .read = chunk_read};
}

// sink_writer appends to buf. It accepts at most max bytes in total (if
// non-zero) and then returns err (which may be NULL for a short write). If
// bad is non-zero, write reports bad bytes instead.
typedef struct {
    so_byte buf[64];
    so_int len;
    so_int max;
    so_error* err;
    so_int bad;
} sink_writer;

static so_error* sink_write(void* self, so_bytes p, so_int* n) {
    sink_writer* w = self;
    if (w->bad != 0) {
        *n = w->bad;
        return NULL;
    }
    so_int room = (w->max != 0 ? w->max : so_countof(w->buf)) - w->len;
    so_int m = p.len < room ? p.len : room;
    memcpy(w->buf + w->len, p.data, (size_t)m);
    w->len += m;
    *n = m;
    return m < p.len ? w->err : NULL;
}

static io_writer sink_writer_as_writer(sink_writer* w) {
    return (io_writer){.self = w, .write = sink_write};
}

static so_string sink_string(sink_writer* w) {
    return (so_string){w->buf, w->len};
}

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

static void test_discard(testing_t* t) {
    so_byte buf[] = {'a', 'b', 'c'};
    so_int n = -1;
    testing_want_equal(t, io_writer_write(io_discard, so_make_slice(so_bytes, buf), &n), NULL);
    testing_want_equal(t, n, 3);
    testing_want_equal(t, io_writer_write(io_discard, (so_bytes){0}, &n), NULL);
    testing_want_equal(t, n, 0);
    testing_want_equal(t, io_write_string(io_discard, so_str("hello"), &n), NULL);
    testing_want_equal(t, n, 5);
    testing_want_equal(t, io_write_string(io_discard, so_str("hello"), NULL), NULL);

    chunk_reader r = {.s = so_str("hello, world."), .k = 5};
    int64_t copied = -1;
    testing_want_equal(t, io_copy(io_discard, chunk_reader_as_reader(&r), &copied), NULL);
    testing_want_equal(t, copied, 13);
}

static void test_limited_reader(testing_t* t) {
    // Limit smaller than underlying reader.
    chunk_reader r = {.s = so_str("hello, world."), .k = 100};
    io_limited_reader lr = io_limit_reader(chunk_reader_as_reader(&r), 5);
    sink_writer w = {0};
    int64_t copied = -1;
    testing_want_equal(t, io_copy(sink_writer_as_writer(&w), io_limited_reader_as_reader(&lr), &copied), NULL);
    testing_want_equal(t, copied, 5);
    testing_want_equal(t, lr.n, 0);
    testing_want_equal(t, sink_string(&w), so_str("hello"));
    testing_want_equal(t, r.s, so_str(", world."));

    // Chunked reads across multiple calls.
    r = (chunk_reader){.s = so_str("abcdefgh"), .k = 2};
    lr = io_limit_reader(chunk_reader_as_reader(&r), 5);
    so_byte abuf[4];
    so_bytes buf = so_make_slice(so_bytes, abuf);
    so_int n = -1;
    testing_want_equal(t, io_limited_reader_read(&lr, buf, &n), NULL);
    testing_want_equal(t, n, 2);
    testing_want_equal(t, lr.n, 3);
    testing_want_equal(t, so_bytes_string(so_slice(buf, 0, n)), so_str("ab"));

    testing_want_equal(t, io_limited_reader_read(&lr, buf, &n), NULL);
    testing_want_equal(t, n, 2);
    testing_want_equal(t, lr.n, 1);
    testing_want_equal(t, so_bytes_string(so_slice(buf, 0, n)), so_str("cd"));

    testing_want_equal(t, io_limited_reader_read(&lr, buf, &n), NULL);
    testing_want_equal(t, n, 1);
    testing_want_equal(t, lr.n, 0);
    testing_want_equal(t, so_bytes_string(so_slice(buf, 0, n)), so_str("e"));

    testing_want_equal(t, io_limited_reader_read(&lr, buf, &n), &io_eof);
    testing_want_equal(t, n, 0);
    testing_want_equal(t, lr.n, 0);

    // Limit larger than underlying reader stops at underlying EOF, leaving remaining n.
    r = (chunk_reader){.s = so_str("hi"), .k = 10};
    lr = io_limit_reader(chunk_reader_as_reader(&r), 10);
    w = (sink_writer){0};
    testing_want_equal(t, io_copy(sink_writer_as_writer(&w), io_limited_reader_as_reader(&lr), &copied), NULL);
    testing_want_equal(t, copied, 2);
    testing_want_equal(t, lr.n, 8);
    testing_want_equal(t, sink_string(&w), so_str("hi"));

    // Zero and negative limits return io_eof without calling the underlying reader; n may be NULL.
    lr = io_limit_reader((io_reader){0}, 0);
    n = -1;
    testing_want_equal(t, io_limited_reader_read(&lr, buf, &n), &io_eof);
    testing_want_equal(t, n, 0);
    testing_want_equal(t, io_limited_reader_read(&lr, buf, NULL), &io_eof);

    lr = io_limit_reader((io_reader){0}, -5);
    n = -1;
    testing_want_equal(t, io_limited_reader_read(&lr, buf, &n), &io_eof);
    testing_want_equal(t, n, 0);
    testing_want_equal(t, lr.n, -5);

    // Underlying error is propagated and n is still decremented for bytes read.
    r = (chunk_reader){.s = so_str("ab"), .k = 10, .err = &err_test, .with_data = true};
    lr = io_limit_reader(chunk_reader_as_reader(&r), 5);
    n = -1;
    testing_want_equal(t, io_limited_reader_read(&lr, buf, &n), &err_test);
    testing_want_equal(t, n, 2);
    testing_want_equal(t, lr.n, 3);

    // Invalid counts panic.
    r = (chunk_reader){.s = so_str("hello"), .k = 1, .bad = -1};
    lr = io_limit_reader(chunk_reader_as_reader(&r), 3);
    testing_want_panic(t, io_limited_reader_read(&lr, buf, NULL));
    r.bad = 4;
    testing_want_panic(t, io_limited_reader_read(&lr, buf, NULL));
}

static void test_copy(testing_t* t) {
    // The default buffer.
    chunk_reader dr = {.s = so_str("hello, world."), .k = 5};
    sink_writer dw = {0};
    int64_t dn = -1;
    testing_want_equal(t, io_copy(sink_writer_as_writer(&dw), chunk_reader_as_reader(&dr), &dn), NULL);
    testing_want_equal(t, dn, 13);
    testing_want_equal(t, sink_string(&dw), so_str("hello, world."));

    // Buffers of different sizes.
    so_string data = so_str("hello, world.");
    so_int chunks[] = {1, 3, 100};
    so_int sizes[] = {1, 4, 64};
    for (size_t i = 0; i < so_countof(chunks); i++) {
        for (size_t j = 0; j < so_countof(sizes); j++) {
            chunk_reader r = {.s = data, .k = chunks[i]};
            sink_writer w = {0};
            so_byte abuf[64];
            so_bytes buf = {abuf, sizes[j], so_countof(abuf)};
            int64_t n = -1;
            so_error* err = io_copy_buffer(sink_writer_as_writer(&w), chunk_reader_as_reader(&r), buf, &n);
            testing_want_equal(t, err, NULL);
            testing_want_equal(t, n, 13);
            testing_want_equal(t, sink_string(&w), data);
        }
    }
}

static void test_copy_edges(testing_t* t) {
    so_byte abuf[4];
    so_bytes buf = so_make_slice(so_bytes, abuf);

    // An empty source copies nothing; n may be NULL.
    chunk_reader r = {.s = so_str(""), .k = 1};
    sink_writer w = {0};
    testing_want_equal(t, io_copy_buffer(sink_writer_as_writer(&w), chunk_reader_as_reader(&r), buf, NULL), NULL);
    testing_want_equal(t, w.len, 0);

    // io_eof together with the last bytes.
    r = (chunk_reader){.s = so_str("hello"), .k = 2, .with_data = true};
    w = (sink_writer){0};
    int64_t n = -1;
    testing_want_equal(t, io_copy_buffer(sink_writer_as_writer(&w), chunk_reader_as_reader(&r), buf, &n), NULL);
    testing_want_equal(t, n, 5);
    testing_want_equal(t, sink_string(&w), so_str("hello"));

    // A read error after the data is written and returned.
    r = (chunk_reader){.s = so_str("hello"), .k = 2, .err = &err_test, .with_data = true};
    w = (sink_writer){0};
    testing_want_equal(t, io_copy_buffer(sink_writer_as_writer(&w), chunk_reader_as_reader(&r), buf, &n), &err_test);
    testing_want_equal(t, n, 5);
    testing_want_equal(t, sink_string(&w), so_str("hello"));
}

static void test_copy_write_errors(testing_t* t) {
    so_byte abuf[4];
    so_bytes buf = so_make_slice(so_bytes, abuf);
    int64_t n = -1;

    // A short write without an error.
    chunk_reader r = {.s = so_str("hello, world."), .k = 100};
    sink_writer w = {.max = 6};
    testing_want_equal(t, io_copy_buffer(sink_writer_as_writer(&w), chunk_reader_as_reader(&r), buf, &n),
                       &io_err_short_write);
    testing_want_equal(t, n, 6);
    testing_want_equal(t, sink_string(&w), so_str("hello,"));

    // A write error.
    r = (chunk_reader){.s = so_str("hello, world."), .k = 100};
    w = (sink_writer){.max = 6, .err = &err_test};
    testing_want_equal(t, io_copy_buffer(sink_writer_as_writer(&w), chunk_reader_as_reader(&r), buf, &n), &err_test);
    testing_want_equal(t, n, 6);

    // Impossible counts.
    so_int bads[] = {-1, 5};
    for (size_t i = 0; i < so_countof(bads); i++) {
        r = (chunk_reader){.s = so_str("hello"), .k = 100};
        w = (sink_writer){.bad = bads[i]};
        testing_want_equal(t, io_copy_buffer(sink_writer_as_writer(&w), chunk_reader_as_reader(&r), buf, &n),
                           &io_err_invalid_write);
        testing_want_equal(t, n, 0);
    }
}

static void test_copy_buffer_panic(testing_t* t) {
    sink_writer w = {0};
    chunk_reader r = {.s = so_str("hello"), .k = 1};
    so_byte abuf[4];
    testing_want_panic(t, io_copy_buffer(sink_writer_as_writer(&w), chunk_reader_as_reader(&r), (so_bytes){0}, NULL));
    r.bad = 5;
    testing_want_panic(
        t, io_copy_buffer(sink_writer_as_writer(&w), chunk_reader_as_reader(&r), so_make_slice(so_bytes, abuf), NULL));
}

static void test_read_full(testing_t* t) {
    const struct {
        so_string data;
        so_int k;
        so_int buf_len;
        bool with_data;
        so_string want;
        so_error* want_err;
    } cases[] = {
        {so_str("hello"), 2, 5, false, so_str("hello"), NULL},
        {so_str("hello, world."), 3, 5, false, so_str("hello"), NULL},
        {so_str("hello"), 5, 5, true, so_str("hello"), NULL},  // io_eof with the data is dropped
        {so_str("hel"), 1, 5, false, so_str("hel"), &io_err_unexpected_eof},
        {so_str("hel"), 2, 5, true, so_str("hel"), &io_err_unexpected_eof},
        {so_str(""), 1, 5, false, so_str(""), &io_eof},
        {so_str(""), 1, 0, false, so_str(""), NULL},
        {so_str("hello"), 1, 0, false, so_str(""), NULL},
    };
    for (size_t i = 0; i < so_countof(cases); i++) {
        chunk_reader r = {.s = cases[i].data, .k = cases[i].k, .with_data = cases[i].with_data};
        so_byte abuf[16];
        so_bytes buf = {abuf, cases[i].buf_len, so_countof(abuf)};
        so_int n = -1;
        testing_want_equal(t, io_read_full(chunk_reader_as_reader(&r), buf, &n), cases[i].want_err);
        testing_want_equal(t, so_bytes_string(so_slice(buf, 0, n)), cases[i].want);
    }
}

static void test_read_full_errors(testing_t* t) {
    so_byte abuf[8];
    so_bytes buf = so_make_slice(so_bytes, abuf);

    // A read error other than io_eof is returned as is; n may be NULL.
    chunk_reader r = {.s = so_str("hel"), .k = 2, .err = &err_test};
    so_int n = -1;
    testing_want_equal(t, io_read_full(chunk_reader_as_reader(&r), buf, &n), &err_test);
    testing_want_equal(t, n, 3);
    r = (chunk_reader){.s = so_str("hel"), .k = 2, .err = &err_test};
    testing_want_equal(t, io_read_full(chunk_reader_as_reader(&r), buf, NULL), &err_test);

    // An invalid count panics.
    r = (chunk_reader){.s = so_str("hello"), .k = 1, .bad = 9};
    testing_want_panic(t, io_read_full(chunk_reader_as_reader(&r), buf, NULL));
    r.bad = -1;
    testing_want_panic(t, io_read_full(chunk_reader_as_reader(&r), buf, NULL));
}

static const testing_test tests[] = {
    {"reader_read", test_reader_read},
    {"write_string", test_write_string},
    {"discard", test_discard},
    {"limited_reader", test_limited_reader},
    {"copy", test_copy},
    {"copy_edges", test_copy_edges},
    {"copy_write_errors", test_copy_write_errors},
    {"copy_buffer_panic", test_copy_buffer_panic},
    {"read_full", test_read_full},
    {"read_full_errors", test_read_full_errors},
};

const testing_suite io_tests = {"io", tests, so_countof(tests)};
