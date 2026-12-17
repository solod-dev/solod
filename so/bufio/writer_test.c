#include "so/bufio/bufio.h"
#include "so/bytes/bytes.h"
#include "so/rand/rand.h"
#include "so/strconv/strconv.h"
#include "so/strings/strings.h"
#include "so/testing/testing.h"
#include "so/utf8/utf8.h"

// The tests follow the writer part of Go's bufio_test.go, except for
// ReadFrom, which is not ported, and the tests for unwrapping a bufio
// writer passed to new or reset, which bufio doesn't do.

static so_error err_fake = errors_new("fake error");

static const so_int bufsizes[] = {0, bufio_min_read_buf_size, 23, 32, 46, 64, 93, 128, 1024, 4096};

static void test_writer(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    static so_byte data[8192];
    static so_byte fixed[4096];
    for (so_int i = 0; i < so_countof(data); i++) {
        data[i] = (so_byte)(' ' + i % ('~' - ' '));
    }
    bytes_buffer w = bytes_new_buffer(a);
    so_int row = 0;
    for (so_int i = 0; i < so_countof(bufsizes); i++) {
        for (so_int j = 0; j < so_countof(bufsizes); j++) {
            for (so_int f = 0; f < 2; f++) {
                // Write nwrite bytes using buffer size bs. Check that the
                // right amount makes it out and that the data is correct.
                testing_row(t, row++);
                so_int nwrite = bufsizes[i];
                so_int bs = bufsizes[j];
                bytes_buffer_reset(&w);
                bufio_writer buf;
                if (f == 0) {
                    buf = bufio_new_writer_size(a, bytes_buffer_as_writer(&w), bs);
                } else {
                    buf = bufio_fixed_writer((so_bytes){fixed, 0, bs > 0 ? bs : so_countof(fixed)},
                                             bytes_buffer_as_writer(&w));
                }
                so_int n;
                testing_want_equal(t, bufio_writer_write(&buf, (so_bytes){data, nwrite, nwrite}, &n), NULL);
                testing_want_equal(t, n, nwrite);
                testing_want_equal(t, bufio_writer_flush(&buf), NULL);
                bufio_writer_free(&buf);
                if (!testing_want_equal(t, bytes_buffer_string(&w), so_bytes_string((so_bytes){data, nwrite, nwrite}))) {
                    break;
                }
            }
        }
    }
    bytes_buffer_free(&w);
}

static void test_writer_append(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    bytes_buffer got = bytes_new_buffer(a);
    so_byte want_buf[2048];
    so_bytes want = {want_buf, 0, so_countof(want_buf)};
    rand_pcg pcg = rand_new_pcg(0, 0);
    rand_rand rn = rand_new(rand_pcg_as_source(&pcg));
    bufio_writer w = bufio_new_writer_size(a, bytes_buffer_as_writer(&got), 64);
    for (so_int i = 0; i < 100; i++) {
        // Obtain a buffer to append to.
        so_bytes b = bufio_writer_available_buffer(&w);
        testing_want_equal(t, bufio_writer_available(&w), b.cap);

        // While not recommended, it is valid to append to a shifted buffer.
        // This forces write to copy the input.
        if (rand_rand_intn(&rn, 8) == 0 && b.cap > 0) b = so_slice(b, 1, 1);

        // Append a random integer of varying width. Go's append would move
        // to new memory if b is too small; use a scratch buffer for that.
        so_byte scratch[16];
        if (b.cap < 12) b = (so_bytes){scratch, 0, so_countof(scratch)};
        int64_t n = (int64_t)rand_rand_intn(&rn, (so_int)1 << rand_rand_intn(&rn, 30));
        want = so_append(strconv_append_int(want, n, 10), ' ');
        b = so_append(strconv_append_int(b, n, 10), ' ');
        bufio_writer_write(&w, b, NULL);
    }
    bufio_writer_flush(&w);
    testing_want_equal(t, bytes_buffer_string(&got), so_bytes_string(want));
    bufio_writer_free(&w);
    bytes_buffer_free(&got);
}

// error_writer writes len(p) * n / m bytes and returns err.
typedef struct error_writer {
    so_int n, m;
    so_error* err;
} error_writer;

static so_error* error_write(void* self, so_bytes p, so_int* n) {
    error_writer* w = self;
    *n = p.len * w->n / w->m;
    return w->err;
}

static void test_write_errors(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    static const struct {
        error_writer w;
        so_error* want;
    } tests[] = {
        {{0, 1, NULL}, &io_err_short_write},
        {{1, 2, NULL}, &io_err_short_write},
        {{1, 1, NULL}, NULL},
        {{0, 1, &err_fake}, &err_fake},
        {{1, 2, &err_fake}, &err_fake},
        {{1, 1, &err_fake}, &err_fake},
    };
    for (so_int i = 0; i < so_countof(tests); i++) {
        testing_row(t, i);
        error_writer ew = tests[i].w;
        bufio_writer buf = bufio_new_writer(a, (io_writer){.self = &ew, .write = error_write});
        testing_want_equal(t, bufio_writer_write_string(&buf, so_str("hello world"), NULL), NULL);
        // Two flushes, to verify the error is sticky.
        testing_want_equal(t, bufio_writer_flush(&buf), tests[i].want);
        testing_want_equal(t, bufio_writer_flush(&buf), tests[i].want);
        // So are writes.
        if (tests[i].want != NULL) {
            so_int n = -1;
            testing_want_equal(t, bufio_writer_write_string(&buf, so_str("x"), &n), tests[i].want);
            testing_want_equal(t, n, 0);
            testing_want_equal(t, bufio_writer_write_byte(&buf, 'x'), tests[i].want);
            testing_want_equal(t, bufio_writer_write_rune(&buf, 0x263A, &n), tests[i].want);
            testing_want_equal(t, n, 0);
        }
        bufio_writer_free(&buf);
    }
}

static void test_flush_keeps_unwritten(testing_t* t) {
    // A short write keeps the unwritten bytes at the start of the buffer.
    so_byte buf[16];
    error_writer ew = {1, 2, &err_fake};
    bufio_writer w = bufio_fixed_writer(so_make_slice(so_bytes, buf), (io_writer){.self = &ew, .write = error_write});
    bufio_writer_write_string(&w, so_str("abcdefgh"), NULL);
    testing_want_equal(t, bufio_writer_flush(&w), &err_fake);
    testing_want_equal(t, bufio_writer_buffered(&w), 4);
    testing_want_equal(t, so_bytes_string((so_bytes){buf, 4, 4}), so_str("efgh"));
}

static void test_write_string(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    strings_builder sb = strings_new_builder(a);
    bufio_writer b = bufio_new_writer_size(a, strings_builder_as_writer(&sb), 8);
    bufio_writer_write_string(&b, so_str("0"), NULL);                          // easy
    bufio_writer_write_string(&b, so_str("123456"), NULL);                     // still easy
    bufio_writer_write_string(&b, so_str("7890"), NULL);                       // easy after flush
    bufio_writer_write_string(&b, so_str("abcdefghijklmnopqrstuvwxy"), NULL);  // hard
    bufio_writer_write_string(&b, so_str("z"), NULL);
    testing_want_equal(t, bufio_writer_flush(&b), NULL);
    testing_want_equal(t, strings_builder_string(&sb), so_str("01234567890abcdefghijklmnopqrstuvwxyz"));
    bufio_writer_free(&b);
    strings_builder_free(&sb);
}

// log_writer records each write call, followed by '|'.
static so_error* log_write(void* self, so_bytes p, so_int* n) {
    strings_builder* log = self;
    strings_builder_write(log, p);
    strings_builder_write_byte(log, '|');
    *n = p.len;
    return NULL;
}

static void test_write_calls(testing_t* t) {
    // Follows Go's TestWriteStringStringWriter: which writes go
    // through the buffer and which go directly to the writer.
    so_byte logbuf[64];
    so_byte buf[8];
    strings_builder log = strings_fixed_builder(so_make_slice(so_bytes, logbuf));
    io_writer lw = {.self = &log, .write = log_write};

    bufio_writer b = bufio_fixed_writer(so_make_slice(so_bytes, buf), lw);
    bufio_writer_write_string(&b, so_str("1234"), NULL);
    testing_want_equal(t, strings_builder_string(&log), so_str(""));
    bufio_writer_write_string(&b, so_str("56789012"), NULL);                   // longer than the buffer
    testing_want_equal(t, strings_builder_string(&log), so_str("12345678|"));  // after filling it
    bufio_writer_flush(&b);
    testing_want_equal(t, strings_builder_string(&log), so_str("12345678|9012|"));

    // Long string, empty buffer: write directly.
    strings_builder_reset(&log);
    bufio_writer_reset(&b, lw);
    bufio_writer_write_string(&b, so_str("123456789"), NULL);
    testing_want_equal(t, strings_builder_string(&log), so_str("123456789|"));

    // Long string, non-empty buffer: fill the buffer, flush, then write the
    // rest directly since it is still longer than the buffer.
    strings_builder_reset(&log);
    bufio_writer_reset(&b, lw);
    bufio_writer_write(&b, so_string_bytes(so_str("abc")), NULL);
    testing_want_equal(t, strings_builder_string(&log), so_str(""));
    bufio_writer_write_string(&b, so_str("123456789012345"), NULL);
    testing_want_equal(t, strings_builder_string(&log), so_str("abc12345|6789012345|"));
}

static void test_read_write_rune(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    enum { n_rune = 1000 };
    bytes_buffer bb = bytes_new_buffer(a);
    bufio_writer w = bufio_new_writer(a, bytes_buffer_as_writer(&bb));
    // Write the runes out using write_rune.
    so_byte buf[utf8_utf_max];
    for (so_rune r = 0; r < n_rune; r++) {
        so_int size = utf8_encode_rune(so_make_slice(so_bytes, buf), r);
        so_int nbytes;
        testing_want_equal(t, bufio_writer_write_rune(&w, r, &nbytes), NULL);
        if (!testing_want_equal(t, nbytes, size)) break;
    }
    bufio_writer_flush(&w);

    // Read them back with read_rune.
    bufio_reader rd = bufio_new_reader(a, bytes_buffer_as_reader(&bb));
    for (so_rune r1 = 0; r1 < n_rune; r1++) {
        so_int size = utf8_encode_rune(so_make_slice(so_bytes, buf), r1);
        so_rune nr;
        so_int nbytes;
        testing_want_equal(t, bufio_reader_read_rune(&rd, &nr, &nbytes), NULL);
        testing_want_equal(t, nr, r1);
        if (!testing_want_equal(t, nbytes, size)) break;
    }
    bufio_reader_free(&rd);
    bufio_writer_free(&w);
    bytes_buffer_free(&bb);
}

static void test_write_invalid_rune(testing_t* t) {
    // Invalid runes, including negative ones, should be written as the
    // replacement character.
    static const so_rune runes[] = {-1, utf8_max_rune + 1};
    for (so_int i = 0; i < so_countof(runes); i++) {
        testing_row(t, i);
        so_byte out[8];
        so_byte buf[16];
        strings_builder sb = strings_fixed_builder(so_make_slice(so_bytes, out));
        bufio_writer w = bufio_fixed_writer(so_make_slice(so_bytes, buf), strings_builder_as_writer(&sb));
        so_int size;
        bufio_writer_write_rune(&w, runes[i], &size);
        bufio_writer_flush(&w);
        testing_want_equal(t, strings_builder_string(&sb), so_str("\uFFFD"));
        testing_want_equal(t, size, 3);
    }
}

static void test_write_rune_small_buffer(testing_t* t) {
    // A buffer smaller than utf8_utf_max still writes whole runes.
    for (so_int bs = 1; bs < utf8_utf_max; bs++) {
        testing_row(t, bs);
        so_byte out[32];
        so_byte buf[utf8_utf_max];
        strings_builder sb = strings_fixed_builder(so_make_slice(so_bytes, out));
        bufio_writer w = bufio_fixed_writer((so_bytes){buf, 0, bs}, strings_builder_as_writer(&sb));
        so_int size;
        testing_want_equal(t, bufio_writer_write_rune(&w, 'a', &size), NULL);
        testing_want_equal(t, size, 1);
        testing_want_equal(t, bufio_writer_write_rune(&w, 0x263A, &size), NULL);  // ☺
        testing_want_equal(t, size, 3);
        testing_want_equal(t, bufio_writer_write_rune(&w, 0x1F600, &size), NULL);  // 😀
        testing_want_equal(t, size, 4);
        testing_want_equal(t, bufio_writer_flush(&w), NULL);
        testing_want_equal(t, strings_builder_string(&sb), so_str("a\u263A\U0001F600"));
    }
}

static void test_write_byte(testing_t* t) {
    // write_byte flushes a full buffer.
    so_byte out[8];
    so_byte buf[2];
    strings_builder sb = strings_fixed_builder(so_make_slice(so_bytes, out));
    bufio_writer w = bufio_fixed_writer(so_make_slice(so_bytes, buf), strings_builder_as_writer(&sb));
    testing_want_equal(t, bufio_writer_write_byte(&w, 'a'), NULL);
    testing_want_equal(t, bufio_writer_write_byte(&w, 'b'), NULL);
    testing_want_equal(t, strings_builder_string(&sb), so_str(""));
    testing_want_equal(t, bufio_writer_write_byte(&w, 'c'), NULL);
    testing_want_equal(t, strings_builder_string(&sb), so_str("ab"));
    testing_want_equal(t, bufio_writer_buffered(&w), 1);

    // A failed flush makes write_byte fail.
    error_writer ew = {0, 1, &err_fake};
    bufio_writer_reset(&w, (io_writer){.self = &ew, .write = error_write});
    bufio_writer_write_byte(&w, 'a');
    bufio_writer_write_byte(&w, 'b');
    testing_want_equal(t, bufio_writer_write_byte(&w, 'c'), &err_fake);
    testing_want_equal(t, bufio_writer_buffered(&w), 2);
}

static void test_writer_reset(testing_t* t) {
    so_byte out1[8], out2[8], buf[16];
    strings_builder buf1 = strings_fixed_builder(so_make_slice(so_bytes, out1));
    strings_builder buf2 = strings_fixed_builder(so_make_slice(so_bytes, out2));
    bufio_writer w = bufio_fixed_writer(so_make_slice(so_bytes, buf), strings_builder_as_writer(&buf1));
    bufio_writer_write_string(&w, so_str("foo"), NULL);

    bufio_writer_reset(&w, strings_builder_as_writer(&buf2));  // and not flushed
    bufio_writer_write_string(&w, so_str("bar"), NULL);
    bufio_writer_flush(&w);
    testing_want_equal(t, strings_builder_string(&buf1), so_str(""));
    testing_want_equal(t, strings_builder_string(&buf2), so_str("bar"));

    // Reset clears the error.
    error_writer ew = {0, 1, &err_fake};
    bufio_writer_reset(&w, (io_writer){.self = &ew, .write = error_write});
    bufio_writer_write_string(&w, so_str("x"), NULL);
    testing_want_equal(t, bufio_writer_flush(&w), &err_fake);
    strings_builder_reset(&buf2);
    bufio_writer_reset(&w, strings_builder_as_writer(&buf2));
    testing_want_equal(t, bufio_writer_flush(&w), NULL);
    bufio_writer_write_string(&w, so_str("baz"), NULL);
    testing_want_equal(t, bufio_writer_flush(&w), NULL);
    testing_want_equal(t, strings_builder_string(&buf2), so_str("baz"));
    testing_want_equal(t, bufio_writer_size(&w), 16);
}

static void test_writer_size(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    io_writer nil = {0};
    bufio_writer w = bufio_new_writer(a, nil);
    testing_want_equal(t, bufio_writer_size(&w), bufio_default_buf_size);
    bufio_writer_free(&w);
    w = bufio_new_writer_size(a, nil, 1234);
    testing_want_equal(t, bufio_writer_size(&w), 1234);
    bufio_writer_free(&w);
    w = bufio_new_writer_size(a, nil, -1);
    testing_want_equal(t, bufio_writer_size(&w), bufio_default_buf_size);
    bufio_writer_free(&w);
}

static void test_available_buffer(testing_t* t) {
    so_byte out[32];
    so_byte buf[16];
    strings_builder sb = strings_fixed_builder(so_make_slice(so_bytes, out));
    bufio_writer w = bufio_fixed_writer(so_make_slice(so_bytes, buf), strings_builder_as_writer(&sb));
    bufio_writer_write_string(&w, so_str("abc"), NULL);
    so_bytes b = bufio_writer_available_buffer(&w);
    testing_want_equal(t, b.len, 0);
    testing_want_equal(t, b.cap, 13);
    testing_want_equal(t, bufio_writer_available(&w), 13);
    testing_want_true(t, b.data == buf + 3);

    // Appending to the available buffer and writing it does not copy.
    b = so_extend(b, so_str("def"));
    testing_want_equal(t, bufio_writer_write(&w, b, NULL), NULL);
    testing_want_equal(t, bufio_writer_buffered(&w), 6);
    bufio_writer_flush(&w);
    testing_want_equal(t, strings_builder_string(&sb), so_str("abcdef"));
}

static so_error* bad_count_write(void* self, so_bytes p, so_int* n) {
    *n = *(so_int*)self;
    return NULL;
}

// want_bad_count checks that a writer returning count panics, both on
// flush and on a direct write.
static void want_bad_count(testing_t* t, so_int count) {
    so_byte buf[16];
    bufio_writer w = bufio_fixed_writer(so_make_slice(so_bytes, buf),
                                        (io_writer){.self = &count, .write = bad_count_write});
    bufio_writer_write_string(&w, so_str("abc"), NULL);
    testing_want_panic(t, bufio_writer_flush(&w));
    bufio_writer_reset(&w, (io_writer){.self = &count, .write = bad_count_write});
    testing_want_panic(t, bufio_writer_write_string(&w, so_str("0123456789abcdefghij"), NULL));
}

static void test_invalid_write_count(testing_t* t) {
    want_bad_count(t, -1);
    want_bad_count(t, 100);
}

static void test_fixed_writer(testing_t* t) {
    so_byte buf[4];
    io_writer nil = {0};
    testing_want_panic(t, bufio_fixed_writer((so_bytes){buf, 0, 0}, nil));
    // The capacity is the buffer size, whatever the length.
    bufio_writer w = bufio_fixed_writer((so_bytes){buf, 0, so_countof(buf)}, nil);
    testing_want_equal(t, bufio_writer_size(&w), 4);
    testing_want_equal(t, bufio_writer_available(&w), 4);
    bufio_writer_free(&w);  // a no-op
}

static void test_as_writer(testing_t* t) {
    so_byte out[16];
    so_byte buf[16];
    strings_builder sb = strings_fixed_builder(so_make_slice(so_bytes, out));
    bufio_writer w = bufio_fixed_writer(so_make_slice(so_bytes, buf), strings_builder_as_writer(&sb));
    so_int n;
    testing_want_equal(t, io_write_string(bufio_writer_as_writer(&w), so_str("hello"), &n), NULL);
    testing_want_equal(t, n, 5);
    testing_want_equal(t, strings_builder_string(&sb), so_str(""));
    bufio_writer_flush(&w);
    testing_want_equal(t, strings_builder_string(&sb), so_str("hello"));
}

static const testing_test tests[] = {
    {"writer", test_writer},
    {"writer_append", test_writer_append},
    {"write_errors", test_write_errors},
    {"flush_keeps_unwritten", test_flush_keeps_unwritten},
    {"write_string", test_write_string},
    {"write_calls", test_write_calls},
    {"read_write_rune", test_read_write_rune},
    {"write_invalid_rune", test_write_invalid_rune},
    {"write_rune_small_buffer", test_write_rune_small_buffer},
    {"write_byte", test_write_byte},
    {"writer_reset", test_writer_reset},
    {"writer_size", test_writer_size},
    {"available_buffer", test_available_buffer},
    {"invalid_write_count", test_invalid_write_count},
    {"fixed_writer", test_fixed_writer},
    {"as_writer", test_as_writer},
};

const testing_suite bufio_writer_tests = {"bufio_writer", tests, so_countof(tests)};
