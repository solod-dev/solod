#include "so/bufio/bufio.h"
#include "so/strings/strings.h"
#include "so/testing/testing.h"
#include "so/utf8/utf8.h"

// The tests follow the reader part of Go's bufio_test.go, except for
// ReadLine and WriteTo, which are not ported. The readers from Go's
// testing/iotest are ported below as small wrappers.

static so_error err_fake = errors_new("fake error");

static so_int min_int(so_int a, so_int b) {
    return a < b ? a : b;
}

// copy_bytes copies min(dst.len, src.len) bytes and returns the count.
static so_int copy_bytes(so_bytes dst, so_string src) {
    so_int n = min_int(dst.len, src.len);
    if (n > 0) memcpy(dst.data, src.data, (size_t)n);
    return n;
}

// --- Test readers ---

// seg_reader returns one segment per read (cut to fit p), then io_eof.
// It returns err (if not NULL) along with the last segment, and counts
// the calls.
typedef struct {
    const so_string* segs;
    so_int len;
    so_error* err;
    so_int step;
    so_int calls;
} seg_reader;

static so_error* seg_read(void* self, so_bytes p, so_int* n) {
    seg_reader* r = self;
    r->calls++;
    if (r->step >= r->len) {
        *n = 0;
        return &io_eof;
    }
    *n = copy_bytes(p, r->segs[r->step++]);
    return r->step == r->len ? r->err : NULL;
}

static io_reader seg_reader_as_reader(seg_reader* r) {
    return (io_reader){.self = r, .read = seg_read};
}

// one_byte_read reads one byte at most from the io_reader at self,
// like iotest.OneByteReader.
static so_error* one_byte_read(void* self, so_bytes p, so_int* n) {
    if (p.len == 0) {
        *n = 0;
        return NULL;
    }
    return io_reader_read(*(io_reader*)self, so_slice(p, 0, 1), n);
}

// half_read reads half as many bytes as requested from the io_reader at
// self, like iotest.HalfReader.
static so_error* half_read(void* self, so_bytes p, so_int* n) {
    return io_reader_read(*(io_reader*)self, so_slice(p, 0, (p.len + 1) / 2), n);
}

// data_err_reader returns the final error with the last data rather than
// after it, like iotest.DataErrReader.
typedef struct {
    io_reader r;
    so_byte data[1024];
    so_bytes unread;
} data_err_reader;

static so_error* data_err_read(void* self, so_bytes p, so_int* n) {
    data_err_reader* r = self;
    so_error* err = NULL;
    *n = 0;
    // Loop because the first call needs two reads:
    // one to get data and a second to look for an error.
    for (;;) {
        if (r->unread.len == 0) {
            so_int m = 0;
            err = io_reader_read(r->r, so_make_slice(so_bytes, r->data), &m);
            r->unread = (so_bytes){r->data, m, so_countof(r->data)};
        }
        if (*n > 0 || err != NULL) break;
        *n = copy_bytes(p, so_bytes_string(r->unread));
        r->unread = so_slice(r->unread, *n, r->unread.len);
    }
    return err;
}

// zero_read returns no data and no error.
static so_error* zero_read(void* self, so_bytes p, so_int* n) {
    *n = 0;
    return NULL;
}

// --- Reading everything ---

// read_all reads b to io_eof into out and returns the data.
static so_string read_all(testing_t* t, bufio_reader* b, so_bytes out) {
    so_int nb = 0;
    for (;;) {
        so_int n;
        so_error* err = bufio_reader_read(b, so_slice(out, nb, out.len), &n);
        nb += n;
        if (err == &io_eof) break;
        if (!testing_want_equal(t, err, NULL)) break;
    }
    return so_bytes_string(so_slice(out, 0, nb));
}

// reads reads b in chunks of m bytes into out and returns the length.
static so_int reads(bufio_reader* b, so_int m, so_byte* out) {
    so_int nb = 0;
    for (;;) {
        so_int n;
        so_error* err = bufio_reader_read(b, (so_bytes){out + nb, m, m}, &n);
        nb += n;
        if (err == &io_eof) break;
    }
    return nb;
}

// read_bytes reads b byte by byte into out and returns the length.
static so_int read_bytes(bufio_reader* b, so_byte* out) {
    so_int nb = 0;
    so_byte c;
    while (bufio_reader_read_byte(b, &c) == NULL) out[nb++] = c;
    return nb;
}

// read_lines reads b line by line into out and returns the length.
static so_int read_lines(bufio_reader* b, mem_allocator* a, so_byte* out) {
    so_int nb = 0;
    for (;;) {
        so_string s;
        so_error* err = bufio_reader_read_string(b, a, '\n', &s);
        if (err != &io_eof) {
            memcpy(out + nb, s.data, (size_t)s.len);
            nb += s.len;
        }
        mem_delete_string(a, s);
        if (err != NULL) break;
    }
    return nb;
}

// --- Tests ---

// rot13_read reads from the io_reader at self and rot13s the result.
static so_error* rot13_read(void* self, so_bytes p, so_int* n) {
    so_error* err = io_reader_read(*(io_reader*)self, p, n);
    for (so_int i = 0; i < *n; i++) {
        so_byte c = p.data[i] | 0x20;  // lowercase byte
        if ('a' <= c && c <= 'm') {
            p.data[i] += 13;
        } else if ('n' <= c && c <= 'z') {
            p.data[i] -= 13;
        }
    }
    return err;
}

static void test_reader_simple(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_byte out[100];

    strings_reader sr = strings_new_reader(so_str("hello world"));
    bufio_reader b = bufio_new_reader(a, strings_reader_as_reader(&sr));
    so_int n = read_bytes(&b, out);
    testing_want_equal(t, so_bytes_string((so_bytes){out, n, n}), so_str("hello world"));

    strings_reader_reset(&sr, so_str("hello world"));
    io_reader src = strings_reader_as_reader(&sr);
    bufio_reader_reset(&b, (io_reader){.self = &src, .read = rot13_read});
    n = read_bytes(&b, out);
    testing_want_equal(t, so_bytes_string((so_bytes){out, n, n}), so_str("uryyb jbeyq"));
    bufio_reader_free(&b);
}

enum { n_texts = 31 };

// text returns the i-th text of test_reader: texts[i] for i < 30 holds i
// letters and a newline; texts[30] holds all of them.
static so_string text(so_int i) {
    static so_byte all[n_texts * n_texts];
    static so_byte texts[n_texts - 1][n_texts];
    static so_int all_len = 0;
    if (all_len == 0) {
        for (so_int j = 0; j < n_texts - 1; j++) {
            for (so_int k = 0; k < j; k++) texts[j][k] = (so_byte)('a' + k % 26);
            texts[j][j] = '\n';
            memcpy(all + all_len, texts[j], (size_t)(j + 1));
            all_len += j + 1;
        }
    }
    if (i == n_texts - 1) return (so_string){all, all_len};
    return (so_string){texts[i], i + 1};
}

static void test_reader(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    static const so_int bufsizes[] = {0, bufio_min_read_buf_size, 23, 32, 46, 64, 93, 128, 1024, 4096};
    static const so_int chunks[] = {1, 2, 3, 4, 5, 7};
    enum { n_makers = 4,
           n_bufreaders = so_countof(chunks) + 2 };
    static so_byte fixed[4096];
    so_int row = 0;
    for (so_int h = 0; h < n_texts; h++) {
        so_string want = text(h);
        for (so_int i = 0; i < n_makers; i++) {
            for (so_int j = 0; j < n_bufreaders; j++) {
                for (so_int k = 0; k < so_countof(bufsizes); k++) {
                    for (so_int f = 0; f < 2; f++) {
                        testing_row(t, row++);
                        strings_reader sr = strings_new_reader(want);
                        io_reader src = strings_reader_as_reader(&sr);
                        data_err_reader der = {.r = src};
                        io_reader rd = src;
                        if (i == 1) rd = (io_reader){.self = &src, .read = one_byte_read};
                        if (i == 2) rd = (io_reader){.self = &src, .read = half_read};
                        if (i == 3) rd = (io_reader){.self = &der, .read = data_err_read};

                        bufio_reader b;
                        if (f == 0) {
                            b = bufio_new_reader_size(a, rd, bufsizes[k]);
                        } else {
                            so_int size = bufsizes[k] < bufio_min_read_buf_size ? bufio_min_read_buf_size : bufsizes[k];
                            b = bufio_fixed_reader((so_bytes){fixed, 0, size}, rd);
                        }

                        so_byte out[1000];
                        so_int n;
                        if (j < so_countof(chunks)) {
                            n = reads(&b, chunks[j], out);
                        } else if (j == so_countof(chunks)) {
                            n = read_bytes(&b, out);
                        } else {
                            n = read_lines(&b, a, out);
                        }
                        bufio_reader_free(&b);
                        if (!testing_want_equal(t, so_bytes_string((so_bytes){out, n, n}), want)) return;
                    }
                }
            }
        }
    }
}

static void test_zero_reader(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    bufio_reader b = bufio_new_reader(a, (io_reader){.read = zero_read});
    testing_want_equal(t, bufio_reader_read_byte(&b, NULL), &io_err_no_progress);
    bufio_reader_free(&b);
}

static void test_read_rune(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    static const struct {
        so_string segs[5];
        so_int len;
    } tests[] = {
        {{{0}}, 0},
        {{so_str("")}, 1},
        {{so_str("日"), so_str("本語")}, 2},
        {{so_str("\u65e5"), so_str("\u672c"), so_str("\u8a9e")}, 3},
        {{so_str("\U000065e5"), so_str("\U0000672c"), so_str("\U00008a9e")}, 3},
        {{so_str("\xe6"), so_str("\x97\xa5\xe6"), so_str("\x9c\xac\xe8\xaa\x9e")}, 3},
        {{so_str("Hello"), so_str(", "), so_str("World"), so_str("!")}, 4},
        {{so_str("Hello"), so_str(", "), so_str(""), so_str("World"), so_str("!")}, 5},
    };
    for (so_int i = 0; i < so_countof(tests); i++) {
        testing_row(t, i);
        so_byte want[64];
        so_int want_len = 0;
        for (so_int j = 0; j < tests[i].len; j++) {
            so_string s = tests[i].segs[j];
            if (s.len > 0) memcpy(want + want_len, s.data, (size_t)s.len);
            want_len += s.len;
        }

        seg_reader sr = {.segs = tests[i].segs, .len = tests[i].len};
        bufio_reader b = bufio_new_reader(a, seg_reader_as_reader(&sr));
        so_byte got[64];
        so_int got_len = 0;
        for (;;) {
            so_rune r;
            so_error* err = bufio_reader_read_rune(&b, &r, NULL);
            if (err != NULL) {
                testing_want_equal(t, err, &io_eof);
                break;
            }
            got_len += utf8_encode_rune((so_bytes){got + got_len, utf8_utf_max, utf8_utf_max}, r);
        }
        bufio_reader_free(&b);
        testing_want_equal(t, so_bytes_string((so_bytes){got, got_len, got_len}),
                           so_bytes_string((so_bytes){want, want_len, want_len}));
    }
}

static void test_unread_rune(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    static const so_string segs[] = {so_str("Hello, world:"), so_str("日本語")};
    seg_reader sr = {.segs = segs, .len = so_countof(segs)};
    bufio_reader b = bufio_new_reader(a, seg_reader_as_reader(&sr));
    so_byte got[64];
    so_int got_len = 0;
    for (;;) {
        so_rune r1;
        so_error* err = bufio_reader_read_rune(&b, &r1, NULL);
        if (err != NULL) {
            testing_want_equal(t, err, &io_eof);
            break;
        }
        got_len += utf8_encode_rune((so_bytes){got + got_len, utf8_utf_max, utf8_utf_max}, r1);
        // Put it back and read it again.
        if (!testing_want_equal(t, bufio_reader_unread_rune(&b), NULL)) break;
        so_rune r2;
        if (!testing_want_equal(t, bufio_reader_read_rune(&b, &r2, NULL), NULL)) break;
        if (!testing_want_equal(t, r1, r2)) break;
    }
    bufio_reader_free(&b);
    testing_want_equal(t, so_bytes_string((so_bytes){got, got_len, got_len}), so_str("Hello, world:日本語"));
}

static void test_no_unread_after_peek_discard(testing_t* t) {
    so_byte buf[bufio_min_read_buf_size];
    for (so_int i = 0; i < 4; i++) {
        testing_row(t, i);
        strings_reader sr = strings_new_reader(so_str("example"));
        bufio_reader b = bufio_fixed_reader(so_make_slice(so_bytes, buf), strings_reader_as_reader(&sr));
        bool rune = i % 2 == 0;
        if (rune) {
            bufio_reader_read_rune(&b, NULL, NULL);
        } else {
            bufio_reader_read_byte(&b, NULL);
        }
        if (i < 2) {
            bufio_reader_peek(&b, 1, NULL);
        } else {
            bufio_reader_discard(&b, 1, NULL);
        }
        if (rune) {
            testing_want_equal(t, bufio_reader_unread_rune(&b), &bufio_err_invalid_unread_rune);
        } else {
            testing_want_equal(t, bufio_reader_unread_byte(&b), &bufio_err_invalid_unread_byte);
        }
    }
}

static void test_unread_byte(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    static const so_string segs[] = {so_str("Hello, "), so_str("world")};
    seg_reader sr = {.segs = segs, .len = so_countof(segs)};
    bufio_reader b = bufio_new_reader(a, seg_reader_as_reader(&sr));
    so_byte got[64];
    so_int got_len = 0;
    for (;;) {
        so_byte b1;
        so_error* err = bufio_reader_read_byte(&b, &b1);
        if (err != NULL) {
            testing_want_equal(t, err, &io_eof);
            break;
        }
        got[got_len++] = b1;
        // Put it back and read it again.
        if (!testing_want_equal(t, bufio_reader_unread_byte(&b), NULL)) break;
        so_byte b2;
        if (!testing_want_equal(t, bufio_reader_read_byte(&b, &b2), NULL)) break;
        if (!testing_want_equal(t, b1, b2)) break;
    }
    bufio_reader_free(&b);
    testing_want_equal(t, so_bytes_string((so_bytes){got, got_len, got_len}), so_str("Hello, world"));
}

static void test_unread_byte_multiple(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    static const so_string segs[] = {so_str("Hello, "), so_str("world")};
    so_string data = so_str("Hello, world");
    for (so_int n = 0; n <= data.len; n++) {
        testing_row(t, n);
        seg_reader sr = {.segs = segs, .len = so_countof(segs)};
        bufio_reader b = bufio_new_reader(a, seg_reader_as_reader(&sr));
        // Read n bytes.
        for (so_int i = 0; i < n; i++) {
            so_byte c;
            testing_want_equal(t, bufio_reader_read_byte(&b, &c), NULL);
            testing_want_equal(t, c, data.data[i]);
        }
        // Unread one byte if there is one.
        if (n > 0) testing_want_equal(t, bufio_reader_unread_byte(&b), NULL);
        // Test that we cannot unread any further.
        testing_want_equal(t, bufio_reader_unread_byte(&b), &bufio_err_invalid_unread_byte);
        bufio_reader_free(&b);
    }
}

// read_to reads up to delim with read_bytes (kind 0), read_slice (kind 1)
// or read_string (kind 2), and checks that it gets want.
static bool read_to(testing_t* t, bufio_reader* b, mem_allocator* a, so_int kind, so_byte delim, so_string want) {
    so_error* err;
    so_string got;
    if (kind == 0) {
        so_bytes line;
        err = bufio_reader_read_bytes(b, a, delim, &line);
        got = so_bytes_string(line);
    } else if (kind == 1) {
        so_bytes line;
        err = bufio_reader_read_slice(b, delim, &line);
        got = so_bytes_string(line);
    } else {
        err = bufio_reader_read_string(b, a, delim, &got);
    }
    bool ok = testing_want_equal(t, err, NULL) && testing_want_equal(t, got, want);
    if (kind != 1) mem_delete_string(a, got);
    return ok;
}

static void test_unread_byte_others(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    // Some input data that is longer than the minimum reader buffer size.
    enum { n = 10 };
    so_byte data[n * 7];
    for (so_int i = 0; i < n; i++) memcpy(data + i * 7, "abcdefg", 7);

    // Try all readers with unread_byte.
    for (so_int kind = 0; kind < 3; kind++) {
        testing_row(t, kind);
        strings_reader sr = strings_new_reader(so_bytes_string(so_make_slice(so_bytes, data)));
        bufio_reader b = bufio_new_reader_size(a, strings_reader_as_reader(&sr), bufio_min_read_buf_size);
        // Read the data with occasional unread_byte calls.
        for (so_int i = 0; i < n; i++) {
            if (!read_to(t, &b, a, kind, 'd', so_str("abcd"))) break;
            for (so_int j = 0; j < 3; j++) {
                testing_want_equal(t, bufio_reader_unread_byte(&b), NULL);
                read_to(t, &b, a, kind, 'd', so_str("d"));
            }
            read_to(t, &b, a, kind, 'g', so_str("efg"));
        }
        // All data should have been read.
        testing_want_equal(t, bufio_reader_read_byte(&b, NULL), &io_eof);
        bufio_reader_free(&b);
    }
}

// Test that unread_rune fails if the preceding operation was not a
// read_rune.
static void test_unread_rune_error(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_byte buf[3];  // all runes in this test are 3 bytes long
    static const so_string segs[] = {so_str("日本語日本語日本語")};
    seg_reader sr = {.segs = segs, .len = so_countof(segs)};
    bufio_reader b = bufio_new_reader(a, seg_reader_as_reader(&sr));
    testing_want_equal(t, bufio_reader_unread_rune(&b), &bufio_err_invalid_unread_rune);
    testing_want_equal(t, bufio_reader_read_rune(&b, NULL, NULL), NULL);
    testing_want_equal(t, bufio_reader_unread_rune(&b), NULL);
    testing_want_equal(t, bufio_reader_unread_rune(&b), &bufio_err_invalid_unread_rune);
    // Test error after read.
    testing_want_equal(t, bufio_reader_read_rune(&b, NULL, NULL), NULL);
    testing_want_equal(t, bufio_reader_read(&b, so_make_slice(so_bytes, buf), NULL), NULL);
    testing_want_equal(t, bufio_reader_unread_rune(&b), &bufio_err_invalid_unread_rune);
    // Test error after read_byte.
    testing_want_equal(t, bufio_reader_read_rune(&b, NULL, NULL), NULL);
    for (so_int i = 0; i < so_countof(buf); i++) testing_want_equal(t, bufio_reader_read_byte(&b, NULL), NULL);
    testing_want_equal(t, bufio_reader_unread_rune(&b), &bufio_err_invalid_unread_rune);
    // Test error after unread_byte.
    testing_want_equal(t, bufio_reader_read_rune(&b, NULL, NULL), NULL);
    testing_want_equal(t, bufio_reader_read_byte(&b, NULL), NULL);
    testing_want_equal(t, bufio_reader_unread_byte(&b), NULL);
    testing_want_equal(t, bufio_reader_unread_rune(&b), &bufio_err_invalid_unread_rune);
    // Test error after read_slice.
    testing_want_equal(t, bufio_reader_read_rune(&b, NULL, NULL), NULL);
    testing_want_equal(t, bufio_reader_read_slice(&b, 0, NULL), &io_eof);
    testing_want_equal(t, bufio_reader_unread_rune(&b), &bufio_err_invalid_unread_rune);
    bufio_reader_free(&b);
}

static void test_unread_rune_at_eof(testing_t* t) {
    // unread_rune/read_rune should error at EOF (was a bug in Go; used to
    // panic).
    so_byte buf[bufio_min_read_buf_size];
    strings_reader sr = strings_new_reader(so_str("x"));
    bufio_reader b = bufio_fixed_reader(so_make_slice(so_bytes, buf), strings_reader_as_reader(&sr));
    bufio_reader_read_rune(&b, NULL, NULL);
    bufio_reader_read_rune(&b, NULL, NULL);
    bufio_reader_unread_rune(&b);
    testing_want_equal(t, bufio_reader_read_rune(&b, NULL, NULL), &io_eof);
}

static void test_buffer_full(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    strings_reader sr = strings_new_reader(
        so_str("And now, hello, world! It is the time for all good men to come to the aid of their party"));
    bufio_reader b = bufio_new_reader_size(a, strings_reader_as_reader(&sr), bufio_min_read_buf_size);
    so_bytes line;
    testing_want_equal(t, bufio_reader_read_slice(&b, '!', &line), &bufio_err_buffer_full);
    testing_want_equal(t, so_bytes_string(line), so_str("And now, hello, "));
    testing_want_equal(t, bufio_reader_read_slice(&b, '!', &line), NULL);
    testing_want_equal(t, so_bytes_string(line), so_str("world!"));
    bufio_reader_free(&b);
}

// want_peek checks that peeking n bytes returns want and err.
static void want_peek(testing_t* t, bufio_reader* b, so_int n, so_string want, so_error* err) {
    so_bytes s;
    testing_want_equal(t, bufio_reader_peek(b, n, &s), err);
    testing_want_equal(t, so_bytes_string(s), want);
}

// want_read checks that reading into p returns want and err.
static void want_read(testing_t* t, bufio_reader* b, so_bytes p, so_string want, so_error* err) {
    so_int n = -1;
    testing_want_equal(t, bufio_reader_read(b, p, &n), err);
    testing_want_equal(t, so_bytes_string(so_slice(p, 0, n)), want);
}

static void test_peek(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_byte pbuf[10];
    so_bytes p = so_make_slice(so_bytes, pbuf);
    // The string is 16 (bufio_min_read_buf_size) long.
    strings_reader sr = strings_new_reader(so_str("abcdefghijklmnop"));
    bufio_reader b = bufio_new_reader_size(a, strings_reader_as_reader(&sr), bufio_min_read_buf_size);
    want_peek(t, &b, 1, so_str("a"), NULL);
    want_peek(t, &b, 4, so_str("abcd"), NULL);
    want_peek(t, &b, -1, so_str(""), &bufio_err_negative_count);
    want_peek(t, &b, 32, so_str("abcdefghijklmnop"), &bufio_err_buffer_full);
    want_read(t, &b, so_slice(p, 0, 3), so_str("abc"), NULL);
    want_peek(t, &b, 1, so_str("d"), NULL);
    want_peek(t, &b, 2, so_str("de"), NULL);
    want_read(t, &b, so_slice(p, 0, 3), so_str("def"), NULL);
    want_peek(t, &b, 4, so_str("ghij"), NULL);
    want_read(t, &b, p, so_str("ghijklmnop"), NULL);
    want_peek(t, &b, 0, so_str(""), NULL);
    want_peek(t, &b, 1, so_str(""), &io_eof);
    bufio_reader_free(&b);

    // Test for Go issue 3022, not exposing a reader's error on a successful
    // peek.
    static const so_string segs[] = {so_str("abcd")};
    seg_reader sgr = {.segs = segs, .len = so_countof(segs), .err = &io_eof};
    b = bufio_new_reader_size(a, seg_reader_as_reader(&sgr), 32);
    want_peek(t, &b, 2, so_str("ab"), NULL);
    want_peek(t, &b, 4, so_str("abcd"), NULL);
    want_read(t, &b, so_slice(p, 0, 5), so_str("abcd"), NULL);
    want_read(t, &b, so_slice(p, 0, 1), so_str(""), &io_eof);
    bufio_reader_free(&b);
}

static void test_unread_byte_large_read(testing_t* t) {
    // A read larger than the buffer bypasses it, but still
    // remembers the last byte for unread_byte.
    so_byte buf[bufio_min_read_buf_size];
    so_byte p[20];
    strings_reader sr = strings_new_reader(so_str("abcdefghijklmnopqrstuvwxyz"));
    bufio_reader b = bufio_fixed_reader(so_make_slice(so_bytes, buf), strings_reader_as_reader(&sr));
    want_read(t, &b, so_make_slice(so_bytes, p), so_str("abcdefghijklmnopqrst"), NULL);
    testing_want_equal(t, bufio_reader_unread_byte(&b), NULL);
    so_byte c;
    testing_want_equal(t, bufio_reader_read_byte(&b, &c), NULL);
    testing_want_equal(t, c, 't');
    testing_want_equal(t, bufio_reader_read_byte(&b, &c), NULL);
    testing_want_equal(t, c, 'u');
}

static void test_peek_then_unread_rune(testing_t* t) {
    // This sequence used to cause a crash in Go.
    so_byte buf[bufio_min_read_buf_size];
    strings_reader sr = strings_new_reader(so_str("x"));
    bufio_reader b = bufio_fixed_reader(so_make_slice(so_bytes, buf), strings_reader_as_reader(&sr));
    bufio_reader_read_rune(&b, NULL, NULL);
    bufio_reader_peek(&b, 1, NULL);
    bufio_reader_unread_rune(&b);
    bufio_reader_read_rune(&b, NULL, NULL);  // used to panic here
}

// bad_count_read returns the count stored at self.
static so_error* bad_count_read(void* self, so_bytes p, so_int* n) {
    *n = *(so_int*)self;
    return NULL;
}

static void test_invalid_read_count(testing_t* t) {
    so_byte buf[bufio_min_read_buf_size];
    so_byte p[100];
    so_int count = -1;
    bufio_reader b = bufio_fixed_reader(so_make_slice(so_bytes, buf), (io_reader){.self = &count, .read = bad_count_read});
    testing_want_panic(t, bufio_reader_read(&b, so_make_slice(so_bytes, p), NULL));
    count = so_countof(p) + 1;
    testing_want_panic(t, bufio_reader_read(&b, so_make_slice(so_bytes, p), NULL));
    count = so_countof(buf) + 1;
    testing_want_panic(t, bufio_reader_read_byte(&b, NULL));
}

// error_then_good_reader fails the first read and fills p on the next ones.
typedef struct {
    bool did_err;
    so_int nread;
} error_then_good_reader;

static so_error* error_then_good_read(void* self, so_bytes p, so_int* n) {
    error_then_good_reader* r = self;
    r->nread++;
    if (!r->did_err) {
        r->did_err = true;
        *n = 0;
        return &err_fake;
    }
    *n = p.len;
    return NULL;
}

static void test_reader_clear_error(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    error_then_good_reader r = {0};
    bufio_reader b = bufio_new_reader(a, (io_reader){.self = &r, .read = error_then_good_read});
    so_byte buf[1];
    testing_want_equal(t, bufio_reader_read(&b, (so_bytes){0}, NULL), NULL);
    testing_want_equal(t, bufio_reader_read(&b, so_make_slice(so_bytes, buf), NULL), &err_fake);
    testing_want_equal(t, bufio_reader_read(&b, (so_bytes){0}, NULL), NULL);
    testing_want_equal(t, bufio_reader_read(&b, so_make_slice(so_bytes, buf), NULL), NULL);
    testing_want_equal(t, r.nread, 2);
    bufio_reader_free(&b);
}

// Test for Go issue 5947.
static void test_read_zero(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    static const so_int sizes[] = {100, 2};
    // Like Go's io.MultiReader of "abc" and a reader that returns no data
    // once before "def".
    static const so_string segs[] = {so_str("abc"), so_str(""), so_str("def")};
    for (so_int i = 0; i < so_countof(sizes); i++) {
        testing_row(t, i);
        seg_reader sr = {.segs = segs, .len = so_countof(segs)};
        bufio_reader b = bufio_new_reader_size(a, seg_reader_as_reader(&sr), sizes[i]);
        so_byte p[50];
        want_read(t, &b, so_make_slice(so_bytes, p), so_str("abc"), NULL);
        want_read(t, &b, so_make_slice(so_bytes, p), so_str(""), NULL);
        want_read(t, &b, so_make_slice(so_bytes, p), so_str("def"), NULL);
        want_read(t, &b, so_make_slice(so_bytes, p), so_str(""), &io_eof);
        bufio_reader_free(&b);
    }
}

static void test_reader_reset(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    strings_reader sr = strings_new_reader(so_str("foo foo"));
    bufio_reader b = bufio_new_reader(a, strings_reader_as_reader(&sr));
    so_byte buf[3];
    testing_want_equal(t, bufio_reader_read(&b, so_make_slice(so_bytes, buf), NULL), NULL);
    testing_want_equal(t, so_bytes_string(so_make_slice(so_bytes, buf)), so_str("foo"));

    strings_reader sr2 = strings_new_reader(so_str("bar bar"));
    bufio_reader_reset(&b, strings_reader_as_reader(&sr2));
    so_byte out[16];
    testing_want_equal(t, read_all(t, &b, so_make_slice(so_bytes, out)), so_str("bar bar"));
    testing_want_equal(t, bufio_reader_size(&b), bufio_default_buf_size);
    bufio_reader_free(&b);
}

static void test_reader_discard(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    enum { alphabet,
           five_then_error,
           no_read };
    static const struct {
        const char* name;
        int r;
        so_int bufsize;  // 0 means 16
        so_int peek;
        so_int n;  // input to discard
        so_int want;
        so_error* wanterr;
        so_int buffered;
    } tests[] = {
        {"normal case", alphabet, .peek = 16, .n = 6, .want = 6, .buffered = 10},
        {"discard causing read", alphabet, .n = 6, .want = 6, .buffered = 10},
        {"discard all without peek", alphabet, .n = 26, .want = 26, .buffered = 0},
        {"discard more than end", alphabet, .n = 27, .want = 26, .wanterr = &io_eof, .buffered = 0},
        // Any error from filling shouldn't show up until we get past the
        // valid bytes. Here we return 5 valid bytes at the same time as an
        // error, but test that we don't see the error from discard.
        {"fill error, discard less", five_then_error, .n = 4, .want = 4, .buffered = 1},
        {"fill error, discard equal", five_then_error, .n = 5, .want = 5, .buffered = 0},
        {"fill error, discard more", five_then_error, .n = 6, .want = 5, .wanterr = &err_fake, .buffered = 0},
        // Discard of 0 shouldn't cause a read.
        {"discard zero", no_read, .n = 0, .want = 0, .buffered = 0},
        {"discard negative", no_read, .n = -1, .want = 0, .wanterr = &bufio_err_negative_count, .buffered = 0},
    };
    static const so_string five[] = {so_str("01234")};
    for (so_int i = 0; i < so_countof(tests); i++) {
        testing_row(t, i);
        testing_log(t, tests[i].name);
        strings_reader sr = strings_new_reader(so_str("abcdefghijklmnopqrstuvwxyz"));
        seg_reader sgr = {.segs = five, .len = tests[i].r == five_then_error ? so_countof(five) : 0, .err = &err_fake};
        io_reader rd = tests[i].r == alphabet ? strings_reader_as_reader(&sr) : seg_reader_as_reader(&sgr);
        bufio_reader b = bufio_new_reader_size(a, rd, tests[i].bufsize);
        if (tests[i].peek > 0) {
            so_bytes peeked;
            testing_want_equal(t, bufio_reader_peek(&b, tests[i].peek, &peeked), NULL);
            testing_want_equal(t, peeked.len, tests[i].peek);
        }
        so_int discarded = -1;
        testing_want_equal(t, bufio_reader_discard(&b, tests[i].n, &discarded), tests[i].wanterr);
        testing_want_equal(t, discarded, tests[i].want);
        testing_want_equal(t, bufio_reader_buffered(&b), tests[i].buffered);
        if (tests[i].r == no_read) testing_want_equal(t, sgr.calls, 0);
        bufio_reader_free(&b);
    }
}

static void test_reader_size(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    io_reader rd = {.read = zero_read};
    bufio_reader b = bufio_new_reader(a, rd);
    testing_want_equal(t, bufio_reader_size(&b), bufio_default_buf_size);
    bufio_reader_free(&b);
    b = bufio_new_reader_size(a, rd, 1234);
    testing_want_equal(t, bufio_reader_size(&b), 1234);
    bufio_reader_free(&b);
    b = bufio_new_reader_size(a, rd, 1);
    testing_want_equal(t, bufio_reader_size(&b), bufio_min_read_buf_size);
    bufio_reader_free(&b);
    so_byte buf[100];
    b = bufio_fixed_reader((so_bytes){buf, 0, so_countof(buf)}, rd);
    testing_want_equal(t, bufio_reader_size(&b), so_countof(buf));
}

// eof_reader returns io_eof along with the data, in the read that consumes
// the last of it.
typedef struct {
    so_bytes buf;
} eof_reader;

static so_error* eof_read(void* self, so_bytes p, so_int* n) {
    eof_reader* r = self;
    so_int m = copy_bytes(p, so_bytes_string(r->buf));
    r->buf = so_slice(r->buf, m, r->buf.len);
    *n = m;
    // Like Go's test, which compares m to the length that's left.
    if (m == 0 || m == r->buf.len) return &io_eof;
    return NULL;
}

static void test_partial_read_eof(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_byte src[10] = {0};
    eof_reader er = {so_make_slice(so_bytes, src)};
    bufio_reader b = bufio_new_reader(a, (io_reader){.self = &er, .read = eof_read});

    // Start by reading 5 of the 10 available bytes.
    so_byte dest[5];
    so_int n = -1;
    testing_want_equal(t, bufio_reader_read(&b, so_make_slice(so_bytes, dest), &n), NULL);
    testing_want_equal(t, n, 5);
    // The reader should have buffered all the content from the io_reader.
    testing_want_equal(t, er.buf.len, 0);
    // To prove the point, check that there are still 5 bytes available.
    testing_want_equal(t, bufio_reader_buffered(&b), 5);
    // This is the second read of 0 bytes.
    testing_want_equal(t, bufio_reader_read(&b, (so_bytes){0}, &n), NULL);
    testing_want_equal(t, n, 0);
    bufio_reader_free(&b);
}

static void test_fixed_reader(testing_t* t) {
    so_byte buf[32];
    strings_reader sr = strings_new_reader(so_str("hello, world! this is long\nend"));
    io_reader rd = strings_reader_as_reader(&sr);
    testing_want_panic(t, bufio_fixed_reader((so_bytes){buf, 0, bufio_min_read_buf_size - 1}, rd));

    // The reader uses the capacity of the buffer, not its length.
    bufio_reader b = bufio_fixed_reader((so_bytes){buf, 0, bufio_min_read_buf_size}, rd);
    testing_want_equal(t, bufio_reader_size(&b), bufio_min_read_buf_size);
    so_bytes line;
    testing_want_equal(t, bufio_reader_read_slice(&b, '\n', &line), &bufio_err_buffer_full);
    testing_want_equal(t, so_bytes_string(line), so_str("hello, world! th"));
    testing_want_true(t, line.data == buf);
    testing_want_equal(t, bufio_reader_read_slice(&b, '\n', &line), NULL);
    testing_want_equal(t, so_bytes_string(line), so_str("is is long\n"));
    testing_want_equal(t, bufio_reader_read_slice(&b, '\n', &line), &io_eof);
    testing_want_equal(t, so_bytes_string(line), so_str("end"));
    bufio_reader_free(&b);
    testing_want_equal(t, bufio_reader_size(&b), 0);
}

static void test_read_bytes(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_string first = so_str("0123456789012345678901234567890123456789\n");
    so_string input = so_str("0123456789012345678901234567890123456789\ntail");
    strings_reader sr = strings_new_reader(input);
    bufio_reader b = bufio_new_reader_size(a, strings_reader_as_reader(&sr), bufio_min_read_buf_size);

    // A line longer than the buffer is collected from several fragments.
    so_bytes line;
    testing_want_equal(t, bufio_reader_read_bytes(&b, a, '\n', &line), NULL);
    testing_want_equal(t, so_bytes_string(line), first);
    testing_want_equal(t, line.cap, line.len);
    mem_delete_slice(a, line);

    so_string s;
    testing_want_equal(t, bufio_reader_read_string(&b, a, '\n', &s), &io_eof);
    testing_want_equal(t, s, so_str("tail"));
    mem_delete_string(a, s);
    testing_want_equal(t, bufio_reader_read_string(&b, a, '\n', &s), &io_eof);
    testing_want_equal(t, s.len, 0);
    mem_delete_string(a, s);

    // A NULL line discards the data without allocating.
    strings_reader_reset(&sr, input);
    bufio_reader_reset(&b, strings_reader_as_reader(&sr));
    testing_want_equal(t, bufio_reader_read_bytes(&b, a, '\n', NULL), NULL);
    testing_want_equal(t, bufio_reader_read_string(&b, a, '\n', NULL), &io_eof);
    bufio_reader_free(&b);
}

static void test_as_reader(testing_t* t) {
    so_byte buf[bufio_min_read_buf_size];
    strings_reader sr = strings_new_reader(so_str("hello"));
    bufio_reader b = bufio_fixed_reader(so_make_slice(so_bytes, buf), strings_reader_as_reader(&sr));
    io_reader r = bufio_reader_as_reader(&b);
    so_byte p[3];
    so_int n = -1;
    testing_want_equal(t, io_reader_read(r, so_make_slice(so_bytes, p), &n), NULL);
    testing_want_equal(t, so_bytes_string((so_bytes){p, n, n}), so_str("hel"));
    testing_want_equal(t, io_reader_read(r, so_make_slice(so_bytes, p), NULL), NULL);
    testing_want_equal(t, io_reader_read(r, so_make_slice(so_bytes, p), &n), &io_eof);
    testing_want_equal(t, n, 0);
}

static const testing_test tests[] = {
    {"reader_simple", test_reader_simple},
    {"reader", test_reader},
    {"zero_reader", test_zero_reader},
    {"read_rune", test_read_rune},
    {"unread_rune", test_unread_rune},
    {"no_unread_after_peek_discard", test_no_unread_after_peek_discard},
    {"unread_byte", test_unread_byte},
    {"unread_byte_multiple", test_unread_byte_multiple},
    {"unread_byte_others", test_unread_byte_others},
    {"unread_byte_large_read", test_unread_byte_large_read},
    {"unread_rune_error", test_unread_rune_error},
    {"unread_rune_at_eof", test_unread_rune_at_eof},
    {"buffer_full", test_buffer_full},
    {"peek", test_peek},
    {"peek_then_unread_rune", test_peek_then_unread_rune},
    {"invalid_read_count", test_invalid_read_count},
    {"reader_clear_error", test_reader_clear_error},
    {"read_zero", test_read_zero},
    {"reader_reset", test_reader_reset},
    {"reader_discard", test_reader_discard},
    {"reader_size", test_reader_size},
    {"partial_read_eof", test_partial_read_eof},
    {"fixed_reader", test_fixed_reader},
    {"read_bytes", test_read_bytes},
    {"as_reader", test_as_reader},
};

const testing_suite bufio_reader_tests = {"bufio_reader", tests, so_countof(tests)};
