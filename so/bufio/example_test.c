#include "so/bufio/bufio.h"
#include "so/bytes/bytes.h"
#include "so/strconv/strconv.h"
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

static void example_writer(testing_t* t) {
    mem_allocator* a = &mem_system;
    strings_builder sb = strings_new_builder(a);
    bufio_writer w = bufio_new_writer(a, strings_builder_as_writer(&sb));
    bufio_writer_write_string(&w, so_str("Hello, "), NULL);
    bufio_writer_write_string(&w, so_str("world!"), NULL);

    // Nothing reaches the underlying writer until the buffer
    // fills up or is flushed.
    testing_want_equal(t, strings_builder_string(&sb), so_str(""));
    bufio_writer_flush(&w);  // Don't forget to flush!
    testing_want_equal(t, strings_builder_string(&sb), so_str("Hello, world!"));

    bufio_writer_free(&w);
    strings_builder_free(&sb);
}

static void example_writer_available_buffer(testing_t* t) {
    // A fixed writer uses a buffer provided by the caller,
    // so it never allocates.
    so_byte out[16];
    so_byte buf[64];
    strings_builder sb = strings_fixed_builder(so_make_slice(so_bytes, out));
    bufio_writer w = bufio_fixed_writer(so_make_slice(so_bytes, buf), strings_builder_as_writer(&sb));

    // Format numbers right into the writer's buffer, without
    // a temporary one. The available buffer stays valid only
    // until the next write.
    for (int64_t i = 1; i <= 4; i++) {
        so_bytes b = bufio_writer_available_buffer(&w);
        b = strconv_append_int(b, i, 10);
        b = so_append(b, ' ');
        bufio_writer_write(&w, b, NULL);
    }
    bufio_writer_flush(&w);
    testing_want_equal(t, strings_builder_string(&sb), so_str("1 2 3 4 "));
}

static void example_scanner_lines(testing_t* t) {
    mem_allocator* a = &mem_system;
    strings_reader sr = strings_new_reader(so_str("first line\nsecond line\r\nlast line"));
    bufio_scanner s = bufio_new_scanner(a, strings_reader_as_reader(&sr));
    so_string want[] = {so_str("first line"), so_str("second line"), so_str("last line")};
    so_int i = 0;
    while (bufio_scanner_scan(&s)) {
        // The text is a view into the scanner's buffer,
        // valid until the next call to scan.
        testing_want_equal(t, bufio_scanner_text(&s), want[i++]);
    }
    testing_want_equal(t, i, 3);
    testing_want_equal(t, bufio_scanner_err(&s), NULL);
    bufio_scanner_free(&s);
}

// Use a scanner to implement a simple word-count utility by scanning
// the input as a sequence of space-delimited tokens.
static void example_scanner_words(testing_t* t) {
    mem_allocator* a = &mem_system;
    so_string input = so_str("Now is the winter of our discontent,\nMade glorious summer by this sun of York.\n");
    strings_reader sr = strings_new_reader(input);
    bufio_scanner s = bufio_new_scanner(a, strings_reader_as_reader(&sr));
    bufio_scanner_split(&s, bufio_scan_words);
    so_int count = 0;
    while (bufio_scanner_scan(&s)) count++;
    testing_want_equal(t, bufio_scanner_err(&s), NULL);
    testing_want_equal(t, count, 15);
    bufio_scanner_free(&s);
}

// A fixed scanner uses the caller's buffer and never allocates. A token
// longer than the buffer stops the scanning with bufio_err_too_long.
static void example_fixed_scanner(testing_t* t) {
    so_byte buf[64];
    strings_reader sr = strings_new_reader(so_str("alpha beta gamma"));
    bufio_scanner s = bufio_fixed_scanner(so_make_slice(so_bytes, buf), strings_reader_as_reader(&sr));
    bufio_scanner_split(&s, bufio_scan_words);
    so_string want[] = {so_str("alpha"), so_str("beta"), so_str("gamma")};
    so_int i = 0;
    while (bufio_scanner_scan(&s)) {
        testing_want_equal(t, bufio_scanner_text(&s), want[i++]);
    }
    testing_want_equal(t, i, 3);
    testing_want_equal(t, bufio_scanner_err(&s), NULL);
}

// int32_split wraps bufio_scan_words and validates each token as a
// 32-bit decimal integer.
static so_error* int32_split(so_bytes data, bool at_eof, so_int* advance, so_bytes* token) {
    so_error* err = bufio_scan_words(data, at_eof, advance, token);
    if (err == NULL && token->data != NULL) {
        int64_t v;
        err = strconv_parse_int(so_bytes_string(*token), 10, 32, &v);
    }
    return err;
}

// Use a scanner with a custom split function (built by wrapping
// bufio_scan_words) to validate 32-bit decimal input.
static void example_scanner_custom(testing_t* t) {
    mem_allocator* a = &mem_system;
    strings_reader sr = strings_new_reader(so_str("1234 5678 1234567901234567890"));
    bufio_scanner s = bufio_new_scanner(a, strings_reader_as_reader(&sr));
    bufio_scanner_split(&s, int32_split);
    so_string want[] = {so_str("1234"), so_str("5678")};
    so_int i = 0;
    while (bufio_scanner_scan(&s)) {
        testing_want_equal(t, bufio_scanner_text(&s), want[i++]);
    }
    testing_want_equal(t, i, 2);
    testing_want_equal(t, bufio_scanner_err(&s), &strconv_err_range);
    bufio_scanner_free(&s);
}

// on_comma splits comma-separated values. A "STOP" value ends scanning
// early; the rest of the input is the final (possibly empty) value.
static so_error* on_comma(so_bytes data, bool at_eof, so_int* advance, so_bytes* token) {
    so_int i = bytes_index_byte(data, ',');
    if (i == -1) {
        if (!at_eof) return NULL;
        // There is one final token to be delivered, which may be empty.
        // Returning bufio_err_final_token stops scanning after it
        // without an error.
        *token = data;
        return &bufio_err_final_token;
    }
    if (so_string_eq(so_bytes_string(so_slice(data, 0, i)), so_str("STOP"))) {
        // A nil token with bufio_err_final_token stops at once.
        *advance = i + 1;
        return &bufio_err_final_token;
    }
    *advance = i + 1;
    *token = so_slice(data, 0, i);
    return NULL;
}

// Use a scanner with a custom split function to parse a comma-separated
// list with an empty final value.
static void example_scanner_empty_final_token(testing_t* t) {
    mem_allocator* a = &mem_system;
    strings_reader sr = strings_new_reader(so_str("1,2,3,4,"));
    bufio_scanner s = bufio_new_scanner(a, strings_reader_as_reader(&sr));
    bufio_scanner_split(&s, on_comma);
    so_string want[] = {so_str("1"), so_str("2"), so_str("3"), so_str("4"), so_str("")};
    so_int i = 0;
    while (bufio_scanner_scan(&s)) {
        testing_want_equal(t, bufio_scanner_text(&s), want[i++]);
    }
    testing_want_equal(t, i, 5);
    testing_want_equal(t, bufio_scanner_err(&s), NULL);
    bufio_scanner_free(&s);
}

// Use a scanner with a custom split function to stop scanning early.
static void example_scanner_early_stop(testing_t* t) {
    mem_allocator* a = &mem_system;
    strings_reader sr = strings_new_reader(so_str("1,2,STOP,4,"));
    bufio_scanner s = bufio_new_scanner(a, strings_reader_as_reader(&sr));
    bufio_scanner_split(&s, on_comma);
    so_string want[] = {so_str("1"), so_str("2")};
    so_int i = 0;
    while (bufio_scanner_scan(&s)) {
        testing_want_equal(t, bufio_scanner_text(&s), want[i++]);
    }
    testing_want_equal(t, i, 2);
    testing_want_equal(t, bufio_scanner_err(&s), NULL);
    bufio_scanner_free(&s);
}

static const testing_test tests[] = {
    {"reader", example_reader},
    {"fixed_reader", example_fixed_reader},
    {"writer", example_writer},
    {"writer_available_buffer", example_writer_available_buffer},
    {"scanner_lines", example_scanner_lines},
    {"scanner_words", example_scanner_words},
    {"fixed_scanner", example_fixed_scanner},
    {"scanner_custom", example_scanner_custom},
    {"scanner_empty_final_token", example_scanner_empty_final_token},
    {"scanner_early_stop", example_scanner_early_stop},
};

const testing_suite bufio_examples = {"bufio_examples", tests, so_countof(tests)};
