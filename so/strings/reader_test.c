#include "so/strings/strings.h"
#include "so/testing/testing.h"
#include "so/utf8/utf8.h"

// The tests follow Go's reader_test.go, plus byte and rune reads (which
// Go's io tests cover) and the errors Go reports as ad-hoc strings.

static void test_reader(testing_t* t) {
    strings_reader r = strings_new_reader(so_str("0123456789"));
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
        so_error* err = strings_reader_seek(&r, tests[i].off, tests[i].seek, &pos);
        testing_want_equal(t, err, tests[i].seekerr);
        if (err != NULL) continue;
        if (tests[i].wantpos != 0) testing_want_equal(t, pos, tests[i].wantpos);
        so_byte buf[20];
        so_bytes b = so_slice(so_slice_from_array(so_bytes, buf), 0, tests[i].n);
        so_int n = -1;
        testing_want_equal(t, strings_reader_read(&r, b, &n), tests[i].readerr);
        testing_want_equal(t, so_string_from_bytes(so_slice(b, 0, n)), tests[i].want);
    }
}

static void test_read_after_big_seek(testing_t* t) {
    strings_reader r = strings_new_reader(so_str("0123456789"));
    testing_want_equal(t, strings_reader_seek(&r, ((int64_t)1 << 31) + 5, io_seek_start, NULL), NULL);
    so_byte buf[10];
    so_int n = -1;
    testing_want_equal(t, strings_reader_read(&r, so_slice_from_array(so_bytes, buf), &n), &io_eof);
    testing_want_equal(t, n, 0);
}

static void test_read_at(testing_t* t) {
    strings_reader r = strings_new_reader(so_str("0123456789"));
    static const struct {
        int64_t off;
        so_int n;
        so_string want;
        so_error* wanterr;
    } tests[] = {
        {0, 10, so_str("0123456789"), NULL},
        {1, 10, so_str("123456789"), &io_eof},
        {1, 9, so_str("123456789"), NULL},
        {10, 0, so_str(""), &io_eof},
        {11, 10, so_str(""), &io_eof},
        {0, 0, so_str(""), NULL},
        {-1, 0, so_str(""), &io_err_offset},
    };
    for (so_int i = 0; i < so_countof(tests); i++) {
        testing_row(t, i);
        so_byte buf[10];
        so_bytes b = so_slice(so_slice_from_array(so_bytes, buf), 0, tests[i].n);
        so_int n = -1;
        testing_want_equal(t, strings_reader_read_at(&r, b, tests[i].off, &n), tests[i].wanterr);
        testing_want_equal(t, so_string_from_bytes(so_slice(b, 0, n)), tests[i].want);
    }
    // read_at doesn't move the reader.
    testing_row(t, -1);
    testing_want_equal(t, strings_reader_len(&r), 10);
}

static void test_write_to(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_string str = so_str("0123456789");
    for (so_int i = 0; i <= str.len; i++) {
        testing_row(t, i);
        so_string s = so_string_slice(str, i, str.len);
        strings_reader r = strings_new_reader(s);
        strings_builder b = strings_new_builder(a);
        int64_t n = -1;
        testing_want_equal(t, strings_reader_write_to(&r, strings_builder_as_writer(&b), &n), NULL);
        testing_want_equal(t, n, s.len);
        testing_want_equal(t, strings_builder_string(&b), s);
        testing_want_equal(t, strings_reader_len(&r), 0);
        strings_builder_free(&b);
    }
}

// limit_writer accepts at most limit bytes per write, failing with err
// (which may be NULL) when it writes less than asked.
typedef struct {
    so_int limit;
    so_error* err;
} limit_writer;

static so_error* limit_write(void* self, so_bytes p, so_int* n) {
    limit_writer* w = self;
    if (p.len <= w->limit) {
        *n = p.len;
        return NULL;
    }
    *n = w->limit;
    return w->err;
}

static void test_write_to_short(testing_t* t) {
    // A short write without an error is io_err_short_write.
    limit_writer lw = {3, NULL};
    io_writer w = {limit_write, &lw};
    strings_reader r = strings_new_reader(so_str("0123456789"));
    int64_t n = -1;
    testing_want_equal(t, strings_reader_write_to(&r, w, &n), &io_err_short_write);
    testing_want_equal(t, n, 3);
    testing_want_equal(t, strings_reader_len(&r), 7);

    // The writer's own error is passed through.
    lw.err = &io_eof;
    testing_want_equal(t, strings_reader_write_to(&r, w, &n), &io_eof);
    testing_want_equal(t, n, 3);
    testing_want_equal(t, strings_reader_len(&r), 4);

    // An impossible count panics.
    lw.limit = -1;
    testing_want_panic(t, strings_reader_write_to(&r, w, NULL));
}

static void test_len_size(testing_t* t) {
    strings_reader r = strings_new_reader(so_str("abc"));
    so_byte buf[1];
    testing_want_equal(t, strings_reader_read(&r, so_slice_from_array(so_bytes, buf), NULL), NULL);
    testing_want_equal(t, strings_reader_len(&r), 2);
    testing_want_equal(t, strings_reader_size(&r), 3);
}

static void test_reset(testing_t* t) {
    strings_reader r = strings_new_reader(so_str("世界"));
    testing_want_equal(t, strings_reader_read_rune(&r, NULL, NULL), NULL);

    strings_reader_reset(&r, so_str("abcdef"));
    testing_want_equal(t, strings_reader_unread_rune(&r), &io_err_unread);
    so_byte buf[10];
    so_int n = -1;
    testing_want_equal(t, strings_reader_read(&r, so_slice_from_array(so_bytes, buf), &n), NULL);
    testing_want_equal(t, so_string_from_bytes(so_slice(so_slice_from_array(so_bytes, buf), 0, n)), so_str("abcdef"));
    testing_want_equal(t, strings_reader_read(&r, so_slice_from_array(so_bytes, buf), &n), &io_eof);
}

static void test_zero(testing_t* t) {
    strings_reader r = {0};
    testing_want_equal(t, strings_reader_len(&r), 0);

    so_int n = -1;
    testing_want_equal(t, strings_reader_read(&r, (so_bytes){0}, &n), &io_eof);
    testing_want_equal(t, n, 0);

    n = -1;
    testing_want_equal(t, strings_reader_read_at(&r, (so_bytes){0}, 11, &n), &io_eof);
    testing_want_equal(t, n, 0);

    so_byte c = 1;
    testing_want_equal(t, strings_reader_read_byte(&r, &c), &io_eof);
    testing_want_equal(t, c, 0);

    so_rune ch = 1;
    so_int size = 1;
    testing_want_equal(t, strings_reader_read_rune(&r, &ch, &size), &io_eof);
    testing_want_equal(t, ch, 0);
    testing_want_equal(t, size, 0);

    strings_reader z = {0};
    int64_t off = -1;
    testing_want_equal(t, strings_reader_seek(&z, 11, io_seek_start, &off), NULL);
    testing_want_equal(t, off, 11);

    z = (strings_reader){0};
    testing_want_equal(t, strings_reader_size(&z), 0);
    testing_want_equal(t, strings_reader_unread_byte(&z), &io_err_unread);
    testing_want_equal(t, strings_reader_unread_rune(&z), &io_err_unread);

    limit_writer lw = {0, NULL};
    int64_t wn = -1;
    testing_want_equal(t, strings_reader_write_to(&z, (io_writer){limit_write, &lw}, &wn), NULL);
    testing_want_equal(t, wn, 0);
}

static void test_read_byte(testing_t* t) {
    strings_reader r = strings_new_reader(so_str("ab"));
    so_byte c = 0;
    testing_want_equal(t, strings_reader_read_byte(&r, &c), NULL);
    testing_want_equal(t, c, 'a');
    testing_want_equal(t, strings_reader_unread_byte(&r), NULL);
    testing_want_equal(t, strings_reader_unread_byte(&r), &io_err_unread);
    testing_want_equal(t, strings_reader_read_byte(&r, &c), NULL);
    testing_want_equal(t, c, 'a');
    testing_want_equal(t, strings_reader_read_byte(&r, &c), NULL);
    testing_want_equal(t, c, 'b');
    testing_want_equal(t, strings_reader_read_byte(&r, &c), &io_eof);
    testing_want_equal(t, c, 0);

    // unread_byte works after any read, even at the end.
    testing_want_equal(t, strings_reader_unread_byte(&r), NULL);
    testing_want_equal(t, strings_reader_read_byte(&r, NULL), NULL);
    testing_want_equal(t, strings_reader_len(&r), 0);
}

static void test_read_rune(testing_t* t) {
    // "a", "世", an invalid byte, then "b".
    strings_reader r = strings_new_reader(so_str(
        "a\xe4\xb8\x96\xff"
        "b"));
    static const struct {
        so_rune ch;
        so_int size;
    } want[] = {{'a', 1}, {0x4E16, 3}, {utf8_rune_error, 1}, {'b', 1}};
    for (so_int i = 0; i < so_countof(want); i++) {
        testing_row(t, i);
        so_rune ch;
        so_int size;
        testing_want_equal(t, strings_reader_read_rune(&r, &ch, &size), NULL);
        testing_want_equal(t, ch, want[i].ch);
        testing_want_equal(t, size, want[i].size);

        // Unread and read the same rune again.
        int64_t pos;
        testing_want_equal(t, strings_reader_unread_rune(&r), NULL);
        testing_want_equal(t, strings_reader_unread_rune(&r), &io_err_unread);
        strings_reader_seek(&r, 0, io_seek_current, &pos);
        testing_want_equal(t, pos, strings_reader_size(&r) - strings_reader_len(&r));
        testing_want_equal(t, strings_reader_read_rune(&r, &ch, NULL), NULL);
        testing_want_equal(t, ch, want[i].ch);
    }
    testing_row(t, -1);
    testing_want_equal(t, strings_reader_read_rune(&r, NULL, NULL), &io_eof);
    testing_want_equal(t, strings_reader_unread_rune(&r), &io_err_unread);
}

static void test_unread_rune_after(testing_t* t) {
    // unread_rune only undoes a read_rune: every other operation clears it.
    so_byte buf[1];
    so_bytes b = so_slice_from_array(so_bytes, buf);
    strings_reader r = strings_new_reader(so_str("abc"));

    strings_reader_read_rune(&r, NULL, NULL);
    strings_reader_read(&r, b, NULL);
    testing_want_equal(t, strings_reader_unread_rune(&r), &io_err_unread);

    strings_reader_read_rune(&r, NULL, NULL);
    strings_reader_unread_byte(&r);
    testing_want_equal(t, strings_reader_unread_rune(&r), &io_err_unread);

    strings_reader_read_rune(&r, NULL, NULL);
    strings_reader_read_byte(&r, NULL);
    testing_want_equal(t, strings_reader_unread_rune(&r), &io_err_unread);

    strings_reader_seek(&r, 0, io_seek_start, NULL);
    strings_reader_read_rune(&r, NULL, NULL);
    strings_reader_seek(&r, 0, io_seek_current, NULL);
    testing_want_equal(t, strings_reader_unread_rune(&r), &io_err_unread);

    strings_reader_read_rune(&r, NULL, NULL);
    limit_writer lw = {10, NULL};
    strings_reader_write_to(&r, (io_writer){limit_write, &lw}, NULL);
    testing_want_equal(t, strings_reader_unread_rune(&r), &io_err_unread);

    // read_at doesn't touch the reader's state.
    strings_reader_seek(&r, 0, io_seek_start, NULL);
    strings_reader_read_rune(&r, NULL, NULL);
    strings_reader_read_at(&r, b, 0, NULL);
    testing_want_equal(t, strings_reader_unread_rune(&r), NULL);
}

static void test_seek_errors(testing_t* t) {
    strings_reader r = strings_new_reader(so_str("0123456789"));
    strings_reader_seek(&r, 3, io_seek_start, NULL);
    int64_t pos = -1;
    testing_want_equal(t, strings_reader_seek(&r, 0, 3, &pos), &io_err_whence);
    testing_want_equal(t, pos, 0);
    testing_want_equal(t, strings_reader_seek(&r, -11, io_seek_end, &pos), &io_err_offset);
    testing_want_equal(t, strings_reader_seek(&r, INT64_MAX, io_seek_current, &pos), &io_err_offset);
    testing_want_equal(t, pos, 0);
    // Failed seeks leave the position alone.
    testing_want_equal(t, strings_reader_len(&r), 7);
    testing_want_equal(t, strings_reader_seek(&r, INT64_MAX, io_seek_start, &pos), NULL);
    testing_want_equal(t, pos, INT64_MAX);
    testing_want_equal(t, strings_reader_len(&r), 0);
}

static void test_as_reader(testing_t* t) {
    strings_reader r = strings_new_reader(so_str("hello"));
    io_reader ir = strings_reader_as_reader(&r);
    so_byte buf[3];
    so_bytes b = so_slice_from_array(so_bytes, buf);
    so_int n = -1;
    testing_want_equal(t, io_reader_read(ir, b, &n), NULL);
    testing_want_equal(t, so_string_from_bytes(so_slice(b, 0, n)), so_str("hel"));
    testing_want_equal(t, io_reader_read(ir, b, NULL), NULL);
    testing_want_equal(t, io_reader_read(ir, b, &n), &io_eof);
    testing_want_equal(t, n, 0);
}

static const testing_test tests[] = {
    {"reader", test_reader},
    {"read_after_big_seek", test_read_after_big_seek},
    {"read_at", test_read_at},
    {"write_to", test_write_to},
    {"write_to_short", test_write_to_short},
    {"len_size", test_len_size},
    {"reset", test_reset},
    {"zero", test_zero},
    {"read_byte", test_read_byte},
    {"read_rune", test_read_rune},
    {"unread_rune_after", test_unread_rune_after},
    {"seek_errors", test_seek_errors},
    {"as_reader", test_as_reader},
};

const testing_suite strings_reader_tests = {"strings_reader", tests, so_countof(tests)};
