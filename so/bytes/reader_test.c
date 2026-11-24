#include "so/bytes/bytes.h"
#include "so/testing/testing.h"

// The reader forwards to strings_reader, whose tests cover the behavior.
// These follow Go's bytes reader_test.go to check that every function
// reaches the reader with the right arguments.

// b views the string s as bytes. The reader never writes to its input.
static so_bytes b(so_string s) {
    return (so_bytes){(so_byte*)s.data, s.len, s.len};
}

static void test_reader(testing_t* t) {
    bytes_reader r = bytes_new_reader(b(so_str("0123456789")));
    static const struct {
        int64_t off;
        int seek;
        so_int n;
        so_string want;
        int64_t wantpos;
        so_error* readerr;
        so_error* seekerr;
    } tests[] = {
        {.seek = io_seek_start, .off = 0, .n = 20, .want = so_str("0123456789")},
        {.seek = io_seek_start, .off = 1, .n = 1, .want = so_str("1")},
        {.seek = io_seek_current, .off = 1, .wantpos = 3, .n = 2, .want = so_str("34")},
        {.seek = io_seek_start, .off = -1, .seekerr = &io_err_offset},
        {.seek = io_seek_start, .off = (int64_t)1 << 33, .wantpos = (int64_t)1 << 33, .readerr = &io_eof},
        {.seek = io_seek_current, .off = 1, .wantpos = ((int64_t)1 << 33) + 1, .readerr = &io_eof},
        {.seek = io_seek_start, .n = 5, .want = so_str("01234")},
        {.seek = io_seek_current, .n = 5, .want = so_str("56789")},
        {.seek = io_seek_end, .off = -1, .n = 1, .wantpos = 9, .want = so_str("9")},
    };
    for (so_int i = 0; i < so_countof(tests); i++) {
        testing_row(t, i);
        int64_t pos = -1;
        so_error* err = bytes_reader_seek(&r, tests[i].off, tests[i].seek, &pos);
        testing_want_equal(t, err, tests[i].seekerr);
        if (err != NULL) continue;
        if (tests[i].wantpos != 0) testing_want_equal(t, pos, tests[i].wantpos);
        so_byte buf[20];
        so_bytes p = so_slice(so_slice_from_array(so_bytes, buf), 0, tests[i].n);
        so_int n = -1;
        testing_want_equal(t, bytes_reader_read(&r, p, &n), tests[i].readerr);
        testing_want_equal(t, so_string_from_bytes(so_slice(p, 0, n)), tests[i].want);
    }
}

static void test_read_at(testing_t* t) {
    bytes_reader r = bytes_new_reader(b(so_str("0123456789")));
    static const struct {
        int64_t off;
        so_int n;
        so_string want;
        so_error* wanterr;
    } tests[] = {
        {0, 10, so_str("0123456789"), NULL},
        {1, 10, so_str("123456789"), &io_eof},
        {1, 9, so_str("123456789"), NULL},
        {11, 10, so_str(""), &io_eof},
        {-1, 0, so_str(""), &io_err_offset},
    };
    for (so_int i = 0; i < so_countof(tests); i++) {
        testing_row(t, i);
        so_byte buf[10];
        so_bytes p = so_slice(so_slice_from_array(so_bytes, buf), 0, tests[i].n);
        so_int n = -1;
        testing_want_equal(t, bytes_reader_read_at(&r, p, tests[i].off, &n), tests[i].wanterr);
        testing_want_equal(t, so_string_from_bytes(so_slice(p, 0, n)), tests[i].want);
    }
    // read_at doesn't move the reader.
    testing_row(t, -1);
    testing_want_equal(t, bytes_reader_len(&r), 10);
}

static void test_write_to(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_string str = so_str("0123456789");
    for (so_int i = 0; i <= str.len; i++) {
        testing_row(t, i);
        so_string s = so_string_slice(str, i, str.len);
        bytes_reader r = bytes_new_reader(b(s));
        bytes_buffer w = bytes_new_buffer(a);
        int64_t n = -1;
        testing_want_equal(t, bytes_reader_write_to(&r, bytes_buffer_as_writer(&w), &n), NULL);
        testing_want_equal(t, n, s.len);
        testing_want_equal(t, bytes_buffer_string(&w), s);
        testing_want_equal(t, bytes_reader_len(&r), 0);
        bytes_buffer_free(&w);
    }
}

static void test_len_size(testing_t* t) {
    bytes_reader r = bytes_new_reader(b(so_str("abc")));
    so_byte buf[1];
    testing_want_equal(t, bytes_reader_read(&r, so_slice_from_array(so_bytes, buf), NULL), NULL);
    testing_want_equal(t, bytes_reader_len(&r), 2);
    testing_want_equal(t, bytes_reader_size(&r), 3);
}

static void test_reset(testing_t* t) {
    bytes_reader r = bytes_new_reader(b(so_str("世界")));
    testing_want_equal(t, bytes_reader_read_rune(&r, NULL, NULL), NULL);

    bytes_reader_reset(&r, b(so_str("abcdef")));
    testing_want_equal(t, bytes_reader_unread_rune(&r), &io_err_unread);
    testing_want_equal(t, bytes_reader_size(&r), 6);
    so_byte buf[10];
    so_int n = -1;
    testing_want_equal(t, bytes_reader_read(&r, so_slice_from_array(so_bytes, buf), &n), NULL);
    testing_want_equal(t, so_string_from_bytes(so_slice(so_slice_from_array(so_bytes, buf), 0, n)), so_str("abcdef"));
    testing_want_equal(t, bytes_reader_read(&r, so_slice_from_array(so_bytes, buf), &n), &io_eof);
}

static void test_zero(testing_t* t) {
    bytes_reader r = {0};
    testing_want_equal(t, bytes_reader_len(&r), 0);
    testing_want_equal(t, bytes_reader_size(&r), 0);
    so_byte buf[1];
    testing_want_equal(t, bytes_reader_read(&r, so_slice_from_array(so_bytes, buf), NULL), &io_eof);
    testing_want_equal(t, bytes_reader_read_byte(&r, NULL), &io_eof);
    testing_want_equal(t, bytes_reader_read_rune(&r, NULL, NULL), &io_eof);
    testing_want_equal(t, bytes_reader_unread_byte(&r), &io_err_unread);
    testing_want_equal(t, bytes_reader_unread_rune(&r), &io_err_unread);
}

static void test_byte_rune(testing_t* t) {
    bytes_reader r = bytes_new_reader(b(so_str("a世")));
    so_byte c = 0;
    testing_want_equal(t, bytes_reader_read_byte(&r, &c), NULL);
    testing_want_equal(t, c, 'a');
    testing_want_equal(t, bytes_reader_unread_byte(&r), NULL);
    testing_want_equal(t, bytes_reader_len(&r), 4);
    testing_want_equal(t, bytes_reader_read_byte(&r, &c), NULL);

    so_rune ch = 0;
    so_int size = 0;
    testing_want_equal(t, bytes_reader_read_rune(&r, &ch, &size), NULL);
    testing_want_equal(t, ch, 0x4E16);
    testing_want_equal(t, size, 3);
    testing_want_equal(t, bytes_reader_unread_rune(&r), NULL);
    testing_want_equal(t, bytes_reader_len(&r), 3);
    // A second unread fails, as in Go's TestReaderDoubleUnreadRune.
    testing_want_equal(t, bytes_reader_unread_rune(&r), &io_err_unread);
    testing_want_equal(t, bytes_reader_read_rune(&r, &ch, NULL), NULL);
    testing_want_equal(t, ch, 0x4E16);
    testing_want_equal(t, bytes_reader_read_rune(&r, NULL, NULL), &io_eof);
}

static void test_as_reader(testing_t* t) {
    bytes_reader r = bytes_new_reader(b(so_str("hello")));
    io_reader ir = bytes_reader_as_reader(&r);
    so_byte buf[3];
    so_bytes p = so_slice_from_array(so_bytes, buf);
    so_int n = -1;
    testing_want_equal(t, io_reader_read(ir, p, &n), NULL);
    testing_want_equal(t, so_string_from_bytes(so_slice(p, 0, n)), so_str("hel"));
    testing_want_equal(t, io_reader_read(ir, p, &n), NULL);
    testing_want_equal(t, so_string_from_bytes(so_slice(p, 0, n)), so_str("lo"));
    testing_want_equal(t, io_reader_read(ir, p, &n), &io_eof);
    testing_want_equal(t, bytes_reader_len(&r), 0);
}

static const testing_test tests[] = {
    {"reader", test_reader},
    {"read_at", test_read_at},
    {"write_to", test_write_to},
    {"len_size", test_len_size},
    {"reset", test_reset},
    {"zero", test_zero},
    {"byte_rune", test_byte_rune},
    {"as_reader", test_as_reader},
};

const testing_suite bytes_reader_tests = {"bytes_reader", tests, so_countof(tests)};
