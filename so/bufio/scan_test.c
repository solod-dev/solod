#include "so/bufio/bufio.h"
#include "so/bytes/bytes.h"
#include "so/strings/strings.h"
#include "so/testing/testing.h"
#include "so/unicode/unicode.h"
#include "so/utf8/utf8.h"

// The tests follow Go's scan_test.go. Go's internal MaxTokenSize hook is
// replaced by bufio_new_scanner_size.

static so_error err_test = errors_new("testError");

enum { small_max_token_size = 256 };  // much smaller for more efficient testing

static void test_space(testing_t* t) {
    // Check the private white space table against the unicode package,
    // through bufio_scan_words: a leading space is skipped, other runes
    // are part of the word.
    for (so_rune r = 0; r <= utf8_max_rune; r++) {
        so_byte buf[utf8_utf_max + 1];
        so_int n = utf8_encode_rune(so_make_slice(so_bytes, buf), r);
        buf[n] = 'x';
        so_int advance;
        so_bytes token;
        bufio_scan_words((so_bytes){buf, n + 1, so_countof(buf)}, true, &advance, &token);
        if (!testing_want_equal(t, token.len == 1, unicode_is_space(r))) {
            testing_row(t, r);
            return;
        }
    }
}

static const so_string scan_tests[] = {
    so_str(""),
    so_str("a"),
    so_str("¼"),
    so_str("☹"),
    so_str("\x81"),    // UTF-8 error
    so_str("\uFFFD"),  // correctly encoded utf8_rune_error
    so_str("abcdefgh"),
    so_str("abc def\n\t\tgh    "),
    so_str("abc¼☹\x81\uFFFD日本語\x82"
           "abc"),
};

static void test_scan_byte(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    for (so_int n = 0; n < so_countof(scan_tests); n++) {
        testing_row(t, n);
        so_string test = scan_tests[n];
        strings_reader sr = strings_new_reader(test);
        bufio_scanner s = bufio_new_scanner(a, strings_reader_as_reader(&sr));
        bufio_scanner_split(&s, bufio_scan_bytes);
        so_int i;
        for (i = 0; bufio_scanner_scan(&s); i++) {
            so_bytes b = bufio_scanner_bytes(&s);
            testing_want_equal(t, b.len, 1);
            testing_want_equal(t, b.data[0], test.data[i]);
        }
        testing_want_equal(t, i, test.len);
        testing_want_equal(t, bufio_scanner_err(&s), NULL);
        bufio_scanner_free(&s);
    }
}

// Test that the rune splitter returns the same sequence of runes (not
// bytes) as decoding the string rune by rune.
static void test_scan_rune(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    for (so_int n = 0; n < so_countof(scan_tests); n++) {
        testing_row(t, n);
        so_string test = scan_tests[n];
        strings_reader sr = strings_new_reader(test);
        bufio_scanner s = bufio_new_scanner(a, strings_reader_as_reader(&sr));
        bufio_scanner_split(&s, bufio_scan_runes);
        so_int rune_count = 0;
        for (so_int i = 0, size = 0; i < test.len; i += size) {
            so_rune expect = utf8_decode_rune_in_string(so_string_slice(test, i, test.len), &size);
            if (!bufio_scanner_scan(&s)) break;
            rune_count++;
            so_rune got = utf8_decode_rune(bufio_scanner_bytes(&s), NULL);
            testing_want_equal(t, got, expect);
        }
        testing_want_true(t, !bufio_scanner_scan(&s));
        testing_want_equal(t, rune_count, utf8_rune_count_in_string(test));
        testing_want_equal(t, bufio_scanner_err(&s), NULL);
        bufio_scanner_free(&s);
    }
}

// Test that the word splitter returns the same data as strings_fields_seq.
static void test_scan_words(testing_t* t) {
    static const so_string word_scan_tests[] = {
        so_str(""),
        so_str(" "),
        so_str("\n"),
        so_str("a"),
        so_str(" a "),
        so_str("abc def"),
        so_str(" abc def "),
        so_str(" abc\tdef\nghi\rjkl\fmno\vpqr\xC2\x85"
               "stu\u00a0\n"),
    };
    mem_allocator* a = testing_allocator(t);
    for (so_int n = 0; n < so_countof(word_scan_tests); n++) {
        testing_row(t, n);
        so_string test = word_scan_tests[n];
        strings_reader sr = strings_new_reader(test);
        bufio_scanner s = bufio_new_scanner(a, strings_reader_as_reader(&sr));
        bufio_scanner_split(&s, bufio_scan_words);
        strings_seq words = strings_fields_seq(test);
        so_string word;
        while (strings_seq_next(&words, &word)) {
            if (!testing_want_true(t, bufio_scanner_scan(&s))) break;
            testing_want_equal(t, bufio_scanner_text(&s), word);
        }
        testing_want_true(t, !bufio_scanner_scan(&s));
        testing_want_equal(t, bufio_scanner_err(&s), NULL);
        bufio_scanner_free(&s);
    }
}

// slow_reader is a reader that returns only a few bytes at a time, to test
// the incremental reads in bufio_scanner_scan.
typedef struct slow_reader {
    so_int max;
    io_reader r;
} slow_reader;

static so_error* slow_read(void* self, so_bytes p, so_int* n) {
    slow_reader* sr = self;
    if (p.len > sr->max) p = so_slice(p, 0, sr->max);
    return io_reader_read(sr->r, p, n);
}

// gen_line writes to buf a predictable but non-trivial line of text of
// length n, including the terminal newline and an occasional carriage
// return. If add_newline is false, the \r and \n are not emitted.
static void gen_line(bytes_buffer* buf, so_int line_num, so_int n, bool add_newline) {
    bytes_buffer_reset(buf);
    bool do_cr = line_num % 5 == 0;
    if (do_cr) n--;
    for (so_int i = 0; i < n - 1; i++) {  // Stop early for \n.
        so_byte c = (so_byte)('a' + (so_byte)(line_num + i));
        if (c == '\n' || c == '\r') c = 'N';  // Don't confuse us.
        bytes_buffer_write_byte(buf, c);
    }
    if (add_newline) {
        if (do_cr) bytes_buffer_write_byte(buf, '\r');
        bytes_buffer_write_byte(buf, '\n');
    }
}

// scan_gen_lines generates 2*small_max_token_size lines of growing length,
// shrinking after small_max_token_size if shrink is set, scans them back
// reading max bytes at a time, and returns the scanner error.
static so_error* scan_gen_lines(testing_t* t, so_int max, bool shrink) {
    mem_allocator* a = testing_allocator(t);
    bytes_buffer tmp = bytes_new_buffer(a);
    bytes_buffer buf = bytes_new_buffer(a);
    so_int j = 0;
    for (so_int line_num = 0; line_num < 2 * small_max_token_size; line_num++) {
        gen_line(&tmp, line_num, j, true);
        if (!shrink || j < small_max_token_size) {
            j++;
        } else {
            j--;
        }
        bytes_buffer_write(&buf, bytes_buffer_bytes(&tmp));
    }
    slow_reader sr = {max, bytes_buffer_as_reader(&buf)};
    bufio_scanner s = bufio_new_scanner_size(a, (io_reader){.self = &sr, .read = slow_read}, small_max_token_size);
    bufio_scanner_split(&s, bufio_scan_lines);
    j = 0;
    for (so_int line_num = 0; bufio_scanner_scan(&s); line_num++) {
        gen_line(&tmp, line_num, j, false);
        if (j < small_max_token_size) {
            j++;
        } else {
            j--;
        }
        if (!testing_want_equal(t, bufio_scanner_text(&s), bytes_buffer_string(&tmp))) break;
    }
    so_error* err = bufio_scanner_err(&s);
    bufio_scanner_free(&s);
    bytes_buffer_free(&buf);
    bytes_buffer_free(&tmp);
    return err;
}

// Test the line splitter, including some carriage returns but no long lines.
static void test_scan_long_lines(testing_t* t) {
    testing_want_equal(t, scan_gen_lines(t, 1, true), NULL);
}

// Test that the line splitter errors out on a long line.
static void test_scan_line_too_long(testing_t* t) {
    testing_want_equal(t, scan_gen_lines(t, 3, false), &bufio_err_too_long);
}

// Test that the line splitter handles a final line without a newline, with
// a carriage return but no newline, and a final empty line with and
// without a carriage return.
static void test_scan_line_no_newline(testing_t* t) {
    static const struct {
        so_string text;
        so_int n_lines;
    } tests[] = {
        {so_str("abcdefghijklmn\nopqrstuvwxyz"), 2},
        {so_str("abcdefghijklmn\nopqrstuvwxyz\r"), 2},
        {so_str("abcdefghijklmn\nopqrstuvwxyz\n\n"), 3},
        {so_str("abcdefghijklmn\nopqrstuvwxyz\n\r"), 3},
    };
    static const so_string lines[] = {so_str("abcdefghijklmn"), so_str("opqrstuvwxyz"), so_str("")};
    mem_allocator* a = testing_allocator(t);
    for (so_int i = 0; i < so_countof(tests); i++) {
        testing_row(t, i);
        strings_reader r = strings_new_reader(tests[i].text);
        slow_reader sr = {7, strings_reader_as_reader(&r)};
        bufio_scanner s = bufio_new_scanner(a, (io_reader){.self = &sr, .read = slow_read});
        so_int line_num = 0;
        for (; bufio_scanner_scan(&s); line_num++) {
            if (!testing_want_true(t, line_num < tests[i].n_lines)) break;
            testing_want_equal(t, bufio_scanner_text(&s), lines[line_num]);
        }
        testing_want_equal(t, line_num, tests[i].n_lines);
        testing_want_equal(t, bufio_scanner_err(&s), NULL);
        bufio_scanner_free(&s);
    }
}

// error_split delivers a little data, then a predictable error.
enum { ok_count = 7 };
static so_int num_splits;

static so_error* error_split(so_bytes data, bool at_eof, so_int* advance, so_bytes* token) {
    if (at_eof) so_panic("didn't get enough data");
    if (num_splits >= ok_count) return &err_test;
    num_splits++;
    *advance = 1;
    *token = so_slice(data, 0, 1);
    return NULL;
}

// Test the correct error is returned when the split function errors out.
static void test_split_error(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    num_splits = 0;
    so_string text = so_str("abcdefghijklmnopqrstuvwxyz");
    strings_reader r = strings_new_reader(text);
    slow_reader sr = {1, strings_reader_as_reader(&r)};
    bufio_scanner s = bufio_new_scanner(a, (io_reader){.self = &sr, .read = slow_read});
    bufio_scanner_split(&s, error_split);
    so_int i;
    for (i = 0; bufio_scanner_scan(&s); i++) {
        testing_want_equal(t, bufio_scanner_text(&s), so_string_slice(text, i, i + 1));
    }
    // Check correct termination location and error.
    testing_want_equal(t, i, ok_count);
    testing_want_equal(t, bufio_scanner_err(&s), &err_test);
    bufio_scanner_free(&s);
}

// eof_split fails on the last entry, after the scanner has seen io_eof.
static bufio_scanner* eof_scanner;
static bool eof_seen;

static so_error* eof_split(so_bytes data, bool at_eof, so_int* advance, so_bytes* token) {
    so_error* err = bufio_scan_words(data, at_eof, advance, token);
    if (token->len > 1) {
        eof_seen = eof_scanner->err == &io_eof;
        err = &err_test;
    }
    return err;
}

// Test that an EOF is overridden by a user-generated scan error.
static void test_err_at_eof(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    strings_reader r = strings_new_reader(so_str("1 2 33"));
    bufio_scanner s = bufio_new_scanner(a, strings_reader_as_reader(&r));
    eof_scanner = &s;
    eof_seen = false;
    bufio_scanner_split(&s, eof_split);
    while (bufio_scanner_scan(&s)) {
    }
    testing_want_true(t, eof_seen);
    testing_want_equal(t, bufio_scanner_err(&s), &err_test);
    bufio_scanner_free(&s);
}

static so_error* always_error_read(void* self, so_bytes p, so_int* n) {
    *n = 0;
    return &err_test;
}

static void test_non_eof_with_empty_read(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    bufio_scanner s = bufio_new_scanner(a, (io_reader){.read = always_error_read});
    testing_want_true(t, !bufio_scanner_scan(&s));
    testing_want_equal(t, bufio_scanner_err(&s), &err_test);
    bufio_scanner_free(&s);
}

static so_error* endless_zeros_read(void* self, so_bytes p, so_int* n) {
    *n = 0;
    return NULL;
}

// Test that scan finishes if we have endless empty reads.
static void test_bad_reader(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    bufio_scanner s = bufio_new_scanner(a, (io_reader){.read = endless_zeros_read});
    testing_want_true(t, !bufio_scanner_scan(&s));
    testing_want_equal(t, bufio_scanner_err(&s), &io_err_no_progress);
    bufio_scanner_free(&s);
}

static void test_scan_words_excessive_white_space(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    static so_byte text[4 * small_max_token_size + 5];
    memset(text, ' ', 4 * small_max_token_size);
    memcpy(text + 4 * small_max_token_size, "ipsum", 5);
    strings_reader r = strings_new_reader(so_bytes_string(so_make_slice(so_bytes, text)));
    bufio_scanner s = bufio_new_scanner_size(a, strings_reader_as_reader(&r), small_max_token_size);
    bufio_scanner_split(&s, bufio_scan_words);
    testing_want_true(t, bufio_scanner_scan(&s));
    testing_want_equal(t, bufio_scanner_text(&s), so_str("ipsum"));
    bufio_scanner_free(&s);
}

// comma_split splits on commas; the rest is the final token.
static so_error* comma_split(so_bytes data, bool at_eof, so_int* advance, so_bytes* token) {
    for (so_int i = 0; i < data.len; i++) {
        if (data.data[i] == ',') {
            *advance = i + 1;
            *token = so_slice(data, 0, i);
            return NULL;
        }
    }
    *token = data;
    return &bufio_err_final_token;
}

// Test that empty tokens, including at end of line or end of file, are
// found by the scanner.
static void test_empty_tokens(testing_t* t) {
    static const so_string values1[] = {so_str("1"), so_str("2"), so_str("3"), so_str("")};
    static const so_string values2[] = {so_str("1"), so_str("2"), so_str("3")};
    static const struct {
        so_string text;
        const so_string* values;
        so_int n;
    } tests[] = {
        {so_str("1,2,3,"), values1, so_countof(values1)},
        {so_str("1,2,3"), values2, so_countof(values2)},
    };
    mem_allocator* a = testing_allocator(t);
    for (so_int k = 0; k < so_countof(tests); k++) {
        testing_row(t, k);
        strings_reader r = strings_new_reader(tests[k].text);
        bufio_scanner s = bufio_new_scanner(a, strings_reader_as_reader(&r));
        bufio_scanner_split(&s, comma_split);
        so_int i;
        for (i = 0; bufio_scanner_scan(&s); i++) {
            if (!testing_want_true(t, i < tests[k].n)) break;
            testing_want_equal(t, bufio_scanner_text(&s), tests[k].values[i]);
        }
        testing_want_equal(t, i, tests[k].n);
        testing_want_equal(t, bufio_scanner_err(&s), NULL);
        bufio_scanner_free(&s);
    }
}

static so_error* loop_at_eof_split(so_bytes data, bool at_eof, so_int* advance, so_bytes* token) {
    if (data.len > 0) {
        *advance = 1;
        *token = so_slice(data, 0, 1);
        return NULL;
    }
    *token = data;
    return NULL;
}

// scan_all scans until the end and returns the number of tokens.
static so_int scan_all(bufio_scanner* s) {
    so_int count = 0;
    while (bufio_scanner_scan(s) && count <= 1000) count++;
    return count;
}

static void test_dont_loop_forever(testing_t* t) {
    // Empty tokens at EOF must panic, not loop forever.
    so_byte buf[16];
    strings_reader r = strings_new_reader(so_str("abc"));
    bufio_scanner s = bufio_fixed_scanner(so_make_slice(so_bytes, buf), strings_reader_as_reader(&r));
    bufio_scanner_split(&s, loop_at_eof_split);
    testing_want_panic(t, scan_all(&s));
}

static void test_blank_lines(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    static so_byte text[1000];
    memset(text, '\n', sizeof(text));
    strings_reader r = strings_new_reader(so_bytes_string(so_make_slice(so_bytes, text)));
    bufio_scanner s = bufio_new_scanner(a, strings_reader_as_reader(&r));
    testing_want_equal(t, scan_all(&s), 1000);
    testing_want_equal(t, bufio_scanner_err(&s), NULL);
    bufio_scanner_free(&s);
}

// data_eof_read returns all its data together with io_eof, as io_reader
// allows.
static so_error* data_eof_read(void* self, so_bytes p, so_int* n) {
    so_string* data = self;
    so_int c = so_copy(p, *data);
    *data = so_string_slice(*data, c, data->len);
    *n = c;
    return data->len == 0 ? &io_eof : NULL;
}

// Test that many tokens that advance the input after io_eof are not
// mistaken for a loop.
static void test_tokens_at_eof(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    static so_byte text[1000];
    memset(text, '\n', sizeof(text));
    so_string data = so_bytes_string(so_make_slice(so_bytes, text));
    bufio_scanner s = bufio_new_scanner(a, (io_reader){.self = &data, .read = data_eof_read});
    testing_want_equal(t, scan_all(&s), 1000);
    testing_want_equal(t, bufio_scanner_err(&s), NULL);
    bufio_scanner_free(&s);
}

static so_int countdown;

static so_error* countdown_split(so_bytes data, bool at_eof, so_int* advance, so_bytes* token) {
    if (countdown > 0) {
        countdown--;
        *advance = 1;
        *token = so_slice(data, 0, 1);
    }
    return NULL;
}

// Check that the looping-at-EOF check doesn't trigger for merely empty
// tokens.
static void test_empty_lines_ok(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    static so_byte text[10000];
    memset(text, '\n', sizeof(text));
    countdown = 10000;
    strings_reader r = strings_new_reader(so_bytes_string(so_make_slice(so_bytes, text)));
    bufio_scanner s = bufio_new_scanner(a, strings_reader_as_reader(&r));
    bufio_scanner_split(&s, countdown_split);
    while (bufio_scanner_scan(&s)) {
    }
    testing_want_equal(t, bufio_scanner_err(&s), NULL);
    testing_want_equal(t, countdown, 0);
    bufio_scanner_free(&s);
}

// Make sure we can read a huge token if a big enough maximum is set.
static void test_huge_buffer(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    enum { n = 2 * bufio_max_scan_token_size };
    static so_byte text[n + 1];
    memset(text, 'x', n);
    text[n] = '\n';
    strings_reader r = strings_new_reader(so_bytes_string(so_make_slice(so_bytes, text)));
    bufio_scanner s = bufio_new_scanner_size(a, strings_reader_as_reader(&r), 3 * bufio_max_scan_token_size);
    so_int count = 0;
    while (bufio_scanner_scan(&s)) {
        testing_want_equal(t, bufio_scanner_text(&s), so_bytes_string((so_bytes){text, n, n}));
        count++;
    }
    testing_want_equal(t, count, 1);
    testing_want_equal(t, bufio_scanner_err(&s), NULL);
    bufio_scanner_free(&s);
}

// negative_eof_read returns an invalid -1 at the end, as though it were
// wrapping the read system call.
static so_error* negative_eof_read(void* self, so_bytes p, so_int* n) {
    so_int* left = self;
    if (*left > 0) {
        so_int c = *left < p.len ? *left : p.len;
        memset(p.data, 'a', (size_t)c);
        p.data[c - 1] = '\n';
        *left -= c;
        *n = c;
        return NULL;
    }
    *n = -1;
    return &io_eof;
}

// Test that the scanner doesn't panic and returns bufio_err_bad_read_count
// on a reader that returns a negative count of bytes read.
static void test_negative_eof_reader(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_int left = 10;
    bufio_scanner s = bufio_new_scanner(a, (io_reader){.self = &left, .read = negative_eof_read});
    testing_want_equal(t, scan_all(&s), 1);
    testing_want_equal(t, bufio_scanner_err(&s), &bufio_err_bad_read_count);
    bufio_scanner_free(&s);
}

// large_read returns an invalid count that is larger than the number of
// bytes requested.
static so_error* large_read(void* self, so_bytes p, so_int* n) {
    *n = p.len + 1;
    return NULL;
}

static void test_large_reader(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    bufio_scanner s = bufio_new_scanner(a, (io_reader){.read = large_read});
    testing_want_equal(t, scan_all(&s), 0);
    testing_want_equal(t, bufio_scanner_err(&s), &bufio_err_bad_read_count);
    bufio_scanner_free(&s);
}

static void test_fixed_scanner(testing_t* t) {
    // A fixed scanner uses only the given buffer and never allocates.
    so_byte buf[8];
    strings_reader r = strings_new_reader(so_str("one\ntwo\nthree\n"));
    bufio_scanner s = bufio_fixed_scanner((so_bytes){buf, 0, so_countof(buf)}, strings_reader_as_reader(&r));
    testing_want_true(t, bufio_scanner_scan(&s));
    testing_want_equal(t, bufio_scanner_text(&s), so_str("one"));
    so_bytes b = bufio_scanner_bytes(&s);
    testing_want_true(t, b.data >= buf && b.data + b.len <= buf + so_countof(buf));
    testing_want_true(t, bufio_scanner_scan(&s));
    testing_want_equal(t, bufio_scanner_text(&s), so_str("two"));
    testing_want_true(t, bufio_scanner_scan(&s));
    testing_want_equal(t, bufio_scanner_text(&s), so_str("three"));
    testing_want_true(t, !bufio_scanner_scan(&s));
    testing_want_equal(t, bufio_scanner_err(&s), NULL);
    bufio_scanner_free(&s);  // a no-op

    // A token fits if the buffer has room for its newline too.
    r = strings_new_reader(so_str("1234567\n"));
    s = bufio_fixed_scanner(so_make_slice(so_bytes, buf), strings_reader_as_reader(&r));
    testing_want_true(t, bufio_scanner_scan(&s));
    testing_want_equal(t, bufio_scanner_text(&s), so_str("1234567"));
    testing_want_true(t, !bufio_scanner_scan(&s));
    testing_want_equal(t, bufio_scanner_err(&s), NULL);

    // A token that doesn't fit is too long, even the last one: the
    // scanner can't see EOF without room for more data.
    r = strings_new_reader(so_str("12345678"));
    s = bufio_fixed_scanner(so_make_slice(so_bytes, buf), strings_reader_as_reader(&r));
    testing_want_true(t, !bufio_scanner_scan(&s));
    testing_want_equal(t, bufio_scanner_err(&s), &bufio_err_too_long);

    // The buffer must have room.
    testing_want_panic(t, bufio_fixed_scanner((so_bytes){0}, strings_reader_as_reader(&r)));
}

// scan_one_line scans a single line of n bytes (plus a newline) with s
// and returns the scanner error.
static so_error* scan_one_line(testing_t* t, bufio_scanner* s, so_int n) {
    if (bufio_scanner_scan(s)) {
        so_string line = bufio_scanner_text(s);
        testing_want_equal(t, line.len, n);
        testing_want_true(t, line.data[0] == 'x' && line.data[n - 1] == 'x');
    }
    return bufio_scanner_err(s);
}

static void test_scanner_size(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    enum { n = bufio_max_scan_token_size };
    static so_byte text[n + 1];
    memset(text, 'x', n);
    text[n] = '\n';
    so_string line = so_bytes_string(so_make_slice(so_bytes, text));

    // The buffer grows from its start size up to the maximum, which
    // includes the newline.
    strings_reader r = strings_new_reader(so_string_slice(line, 1, line.len));
    bufio_scanner s = bufio_new_scanner(a, strings_reader_as_reader(&r));
    testing_want_equal(t, scan_one_line(t, &s, n - 1), NULL);
    bufio_scanner_free(&s);

    // Beyond the default maximum, the token is too long.
    r = strings_new_reader(line);
    s = bufio_new_scanner(a, strings_reader_as_reader(&r));
    testing_want_equal(t, scan_one_line(t, &s, n), &bufio_err_too_long);
    bufio_scanner_free(&s);

    // A non-positive size means the default.
    for (so_int size = -1; size <= 0; size++) {
        r = strings_new_reader(so_string_slice(line, 1, line.len));
        s = bufio_new_scanner_size(a, strings_reader_as_reader(&r), size);
        testing_want_equal(t, scan_one_line(t, &s, n - 1), NULL);
        bufio_scanner_free(&s);
    }

    // A larger maximum fits the token.
    r = strings_new_reader(line);
    s = bufio_new_scanner_size(a, strings_reader_as_reader(&r), n + 1);
    testing_want_equal(t, scan_one_line(t, &s, n), NULL);
    bufio_scanner_free(&s);
}

static so_error* advance_split(so_bytes data, bool at_eof, so_int* advance, so_bytes* token) {
    *advance = data.data[0] == '-' ? -1 : data.len + 1;
    return NULL;
}

static void test_bad_advance(testing_t* t) {
    static const struct {
        so_string text;
        so_error* err;
    } tests[] = {
        {so_str("-"), &bufio_err_negative_advance},
        {so_str("+"), &bufio_err_advance_too_far},
    };
    for (so_int i = 0; i < so_countof(tests); i++) {
        testing_row(t, i);
        so_byte buf[16];
        strings_reader r = strings_new_reader(tests[i].text);
        bufio_scanner s = bufio_fixed_scanner(so_make_slice(so_bytes, buf), strings_reader_as_reader(&r));
        bufio_scanner_split(&s, advance_split);
        testing_want_true(t, !bufio_scanner_scan(&s));
        testing_want_equal(t, bufio_scanner_err(&s), tests[i].err);
    }
}

static void test_split_after_scan(testing_t* t) {
    so_byte buf[16];
    strings_reader r = strings_new_reader(so_str("abc\n"));
    bufio_scanner s = bufio_fixed_scanner(so_make_slice(so_bytes, buf), strings_reader_as_reader(&r));
    bufio_scanner_scan(&s);
    testing_want_panic(t, bufio_scanner_split(&s, bufio_scan_words));
}

static const testing_test tests[] = {
    {"space", test_space},
    {"scan_byte", test_scan_byte},
    {"scan_rune", test_scan_rune},
    {"scan_words", test_scan_words},
    {"scan_long_lines", test_scan_long_lines},
    {"scan_line_too_long", test_scan_line_too_long},
    {"scan_line_no_newline", test_scan_line_no_newline},
    {"split_error", test_split_error},
    {"err_at_eof", test_err_at_eof},
    {"non_eof_with_empty_read", test_non_eof_with_empty_read},
    {"bad_reader", test_bad_reader},
    {"scan_words_excessive_white_space", test_scan_words_excessive_white_space},
    {"empty_tokens", test_empty_tokens},
    {"dont_loop_forever", test_dont_loop_forever},
    {"blank_lines", test_blank_lines},
    {"empty_lines_ok", test_empty_lines_ok},
    {"tokens_at_eof", test_tokens_at_eof},
    {"huge_buffer", test_huge_buffer},
    {"negative_eof_reader", test_negative_eof_reader},
    {"large_reader", test_large_reader},
    {"fixed_scanner", test_fixed_scanner},
    {"scanner_size", test_scanner_size},
    {"bad_advance", test_bad_advance},
    {"split_after_scan", test_split_after_scan},
};

const testing_suite bufio_scanner_tests = {"bufio_scanner", tests, so_countof(tests)};
