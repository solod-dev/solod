#include <limits.h>
#include "so/bytes/bytes.h"
#include "so/json/json.h"
#include "so/testing/testing.h"

static double f64_from_bits(uint64_t bits) {
    double f = 0.0;
    memcpy(&f, &bits, sizeof(f));
    return f;
}

static so_error test_err_write = errors_new("write failed");

typedef struct {
    so_int limit;  // fail once total bytes written would exceed limit
    so_int written;
    bool short_no_err;
} fail_writer;

static so_error* fail_write(void* self, so_bytes p, so_int* n) {
    fail_writer* w = (fail_writer*)self;
    if (w->short_no_err) {
        *n = p.len > 0 ? p.len - 1 : 0;
        w->written += *n;
        return NULL;
    }
    if (w->written + p.len > w->limit) {
        *n = 0;
        return &test_err_write;
    }
    w->written += p.len;
    *n = p.len;
    return NULL;
}

static void test_primitives(testing_t* t) {
    so_byte out[128];

    // null
    bytes_buffer b = bytes_fixed_buffer((so_bytes){out, 0, sizeof(out)});
    json_encoder e = json_new_encoder(bytes_buffer_as_writer(&b));
    json_encoder_null(&e);
    json_encoder_flush(&e);
    testing_want_equal(t, json_encoder_err(&e), NULL);
    testing_want_equal(t, bytes_buffer_string(&b), so_str("null"));

    // bools
    bytes_buffer_reset(&b);
    e = json_new_encoder(bytes_buffer_as_writer(&b));
    json_encoder_begin_array(&e);
    json_encoder_bool(&e, true);
    json_encoder_bool(&e, false);
    json_encoder_end_array(&e);
    json_encoder_flush(&e);
    testing_want_equal(t, json_encoder_err(&e), NULL);
    testing_want_equal(t, bytes_buffer_string(&b), so_str("[true,false]"));

    // ints and uints
    bytes_buffer_reset(&b);
    e = json_new_encoder(bytes_buffer_as_writer(&b));
    json_encoder_begin_array(&e);
    json_encoder_int(&e, 0);
    json_encoder_int(&e, -1);
    json_encoder_int(&e, INT64_MIN);
    json_encoder_int(&e, INT64_MAX);
    json_encoder_uint(&e, 0);
    json_encoder_uint(&e, UINT64_MAX);
    json_encoder_end_array(&e);
    json_encoder_flush(&e);
    testing_want_equal(t, json_encoder_err(&e), NULL);
    testing_want_equal(t, bytes_buffer_string(&b),
                       so_str("[0,-1,-9223372036854775808,9223372036854775807,0,18446744073709551615]"));

    // floats
    bytes_buffer_reset(&b);
    e = json_new_encoder(bytes_buffer_as_writer(&b));
    json_encoder_begin_array(&e);
    json_encoder_float(&e, 0.0);
    json_encoder_float(&e, -0.0);
    json_encoder_float(&e, 0.75);
    json_encoder_float(&e, 3.141592653589793);
    json_encoder_end_array(&e);
    json_encoder_flush(&e);
    testing_want_equal(t, json_encoder_err(&e), NULL);
    testing_want_equal(t, bytes_buffer_string(&b), so_str("[0,-0,0.75,3.141592653589793]"));
}

static void test_strings(testing_t* t) {
    static const struct {
        so_string raw;
        so_string decoded;
        so_string encoded;
    } cases[] = {
#include "so/json/testdata/strings.inc"
    };

    mem_allocator* a = testing_allocator(t);
    bytes_buffer b = bytes_new_buffer(a);
    for (so_int i = 0; i < so_countof(cases); i++) {
        testing_row(t, i);
        bytes_buffer_reset(&b);
        json_encoder e = json_new_encoder(bytes_buffer_as_writer(&b));
        json_encoder_str(&e, cases[i].decoded);
        json_encoder_flush(&e);
        testing_want_equal(t, json_encoder_err(&e), NULL);
        testing_want_equal(t, bytes_buffer_string(&b), cases[i].encoded);
    }

    // U+2028 and U+2029 are passed through as raw UTF-8 (strict RFC 8259).
    bytes_buffer_reset(&b);
    json_encoder e = json_new_encoder(bytes_buffer_as_writer(&b));
    json_encoder_str(&e, so_str("\xe2\x80\xa8\xe2\x80\xa9"));
    json_encoder_flush(&e);
    testing_want_equal(t, json_encoder_err(&e), NULL);
    testing_want_equal(t, bytes_buffer_string(&b), so_str("\"\xe2\x80\xa8\xe2\x80\xa9\""));

    // json_encoder_cstr matches json_encoder_str.
    bytes_buffer_reset(&b);
    e = json_new_encoder(bytes_buffer_as_writer(&b));
    json_encoder_cstr(&e, "hello\n\"world\"");
    json_encoder_flush(&e);
    testing_want_equal(t, json_encoder_err(&e), NULL);
    testing_want_equal(t, bytes_buffer_string(&b), so_str("\"hello\\n\\\"world\\\"\""));

    bytes_buffer_free(&b);
}

static void test_containers(testing_t* t) {
    so_byte out[256];
    bytes_buffer b = bytes_fixed_buffer((so_bytes){out, 0, sizeof(out)});
    json_encoder e = json_new_encoder(bytes_buffer_as_writer(&b));

    json_encoder_begin_object(&e);
    json_encoder_cstr(&e, "empty_obj");
    json_encoder_begin_object(&e);
    json_encoder_end_object(&e);
    json_encoder_cstr(&e, "empty_arr");
    json_encoder_begin_array(&e);
    json_encoder_end_array(&e);
    json_encoder_cstr(&e, "nested");
    json_encoder_begin_object(&e);
    json_encoder_cstr(&e, "x");
    json_encoder_int(&e, 1);
    json_encoder_cstr(&e, "y");
    json_encoder_begin_array(&e);
    json_encoder_int(&e, 2);
    json_encoder_int(&e, 3);
    json_encoder_end_array(&e);
    json_encoder_end_object(&e);
    json_encoder_end_object(&e);
    json_encoder_flush(&e);

    testing_want_equal(t, json_encoder_err(&e), NULL);
    testing_want_equal(
        t, bytes_buffer_string(&b),
        so_str("{\"empty_obj\":{},\"empty_arr\":[],\"nested\":{\"x\":1,\"y\":[2,3]}}"));
}

static void test_long_output_roundtrip(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    bytes_buffer b = bytes_new_buffer(a);
    json_encoder e = json_new_encoder(bytes_buffer_as_writer(&b));

    json_encoder_begin_array(&e);
    for (int64_t i = 0; i < 100; i++) {
        json_encoder_begin_object(&e);
        json_encoder_cstr(&e, "i");
        json_encoder_int(&e, i);
        json_encoder_cstr(&e, "s");
        json_encoder_cstr(&e, "item \"quoted\" \t line\n");
        json_encoder_end_object(&e);
    }
    json_encoder_end_array(&e);
    json_encoder_flush(&e);
    testing_want_equal(t, json_encoder_err(&e), NULL);
    testing_want_true(t, bytes_buffer_len(&b) > 2048);

    // Decode it back and verify every entry.
    json_decoder d = json_bytes_decoder(a, bytes_buffer_bytes(&b));
    testing_want_true(t, json_decoder_next(&d));
    testing_want_equal(t, (int)json_decoder_kind(&d), (int)json_kind_arr_beg);
    for (int64_t i = 0; i < 100; i++) {
        testing_want_true(t, json_decoder_next(&d));  // {
        testing_want_true(t, json_decoder_next(&d));  // "i"
        testing_want_true(t, json_decoder_next(&d));  // i
        testing_want_equal(t, json_decoder_int(&d), i);
        testing_want_true(t, json_decoder_next(&d));  // "s"
        testing_want_true(t, json_decoder_next(&d));  // value
        testing_want_equal(t, json_decoder_str(&d), so_str("item \"quoted\" \t line\n"));
        testing_want_true(t, json_decoder_next(&d));  // }
    }
    testing_want_true(t, json_decoder_next(&d));  // ]
    testing_want_true(t, !json_decoder_next(&d));
    testing_want_equal(t, json_decoder_err(&d), NULL);

    json_decoder_free(&d);
    bytes_buffer_free(&b);
}

static void test_errors(testing_t* t) {
    // Non-finite floats: NaN, +Inf, -Inf.
    const uint64_t non_finite[] = {
        UINT64_C(0x7ff8000000000000),  // NaN
        UINT64_C(0x7ff0000000000000),  // +Inf
        UINT64_C(0xfff0000000000000),  // -Inf
    };
    for (so_int i = 0; i < so_countof(non_finite); i++) {
        testing_row(t, i);
        json_encoder e = json_new_encoder(io_discard);
        json_encoder_float(&e, f64_from_bits(non_finite[i]));
        testing_want_equal(t, json_encoder_err(&e), &json_err_non_finite);
        json_encoder_flush(&e);
        testing_want_equal(t, json_encoder_err(&e), &json_err_non_finite);
    }

    // Invalid UTF-8 string.
    json_encoder e = json_new_encoder(io_discard);
    json_encoder_str(&e, so_str("bad\xffutf8"));
    testing_want_equal(t, json_encoder_err(&e), &json_err_value);

    // Flushing empty document.
    e = json_new_encoder(io_discard);
    json_encoder_flush(&e);
    testing_want_equal(t, json_encoder_err(&e), &json_err_syntax);

    // Second root value.
    e = json_new_encoder(io_discard);
    json_encoder_int(&e, 1);
    json_encoder_int(&e, 2);
    testing_want_equal(t, json_encoder_err(&e), &json_err_syntax);

    // Non-string object key.
    e = json_new_encoder(io_discard);
    json_encoder_begin_object(&e);
    json_encoder_int(&e, 1);
    testing_want_equal(t, json_encoder_err(&e), &json_err_syntax);

    // Key without value on end_object.
    e = json_new_encoder(io_discard);
    json_encoder_begin_object(&e);
    json_encoder_cstr(&e, "k");
    json_encoder_end_object(&e);
    testing_want_equal(t, json_encoder_err(&e), &json_err_syntax);

    // Mismatched close tokens.
    e = json_new_encoder(io_discard);
    json_encoder_begin_object(&e);
    json_encoder_end_array(&e);
    testing_want_equal(t, json_encoder_err(&e), &json_err_syntax);

    e = json_new_encoder(io_discard);
    json_encoder_begin_array(&e);
    json_encoder_end_object(&e);
    testing_want_equal(t, json_encoder_err(&e), &json_err_syntax);

    // Stray close token at depth 0.
    e = json_new_encoder(io_discard);
    json_encoder_end_object(&e);
    testing_want_equal(t, json_encoder_err(&e), &json_err_syntax);

    e = json_new_encoder(io_discard);
    json_encoder_end_array(&e);
    testing_want_equal(t, json_encoder_err(&e), &json_err_syntax);

    // Unclosed container on flush.
    e = json_new_encoder(io_discard);
    json_encoder_begin_array(&e);
    json_encoder_int(&e, 1);
    json_encoder_flush(&e);
    testing_want_equal(t, json_encoder_err(&e), &json_err_syntax);

    // Depth limit: json_max_depth succeeds, json_max_depth + 1 fails.
    e = json_new_encoder(io_discard);
    for (so_int i = 0; i < json_max_depth; i++) {
        json_encoder_begin_array(&e);
    }
    for (so_int i = 0; i < json_max_depth; i++) {
        json_encoder_end_array(&e);
    }
    json_encoder_flush(&e);
    testing_want_equal(t, json_encoder_err(&e), NULL);

    e = json_new_encoder(io_discard);
    for (so_int i = 0; i < json_max_depth + 1; i++) {
        json_encoder_begin_array(&e);
    }
    testing_want_equal(t, json_encoder_err(&e), &json_err_depth);
}

static void test_writer_errors(testing_t* t) {
    // Failing writer propagates its error on drain/flush.
    fail_writer fw = {.limit = 0};
    json_encoder e = json_new_encoder((io_writer){.self = &fw, .write = fail_write});
    json_encoder_int(&e, 42);
    json_encoder_flush(&e);
    testing_want_equal(t, json_encoder_err(&e), &test_err_write);

    // Short write without explicit error yields io_err_short_write.
    fw = (fail_writer){.short_no_err = true};
    e = json_new_encoder((io_writer){.self = &fw, .write = fail_write});
    json_encoder_cstr(&e, "hello");
    json_encoder_flush(&e);
    testing_want_equal(t, json_encoder_err(&e), &io_err_short_write);

    // Flush drains bytes written before a sticky syntax error.
    so_byte out[64];
    bytes_buffer b = bytes_fixed_buffer((so_bytes){out, 0, sizeof(out)});
    e = json_new_encoder(bytes_buffer_as_writer(&b));
    json_encoder_begin_array(&e);
    json_encoder_int(&e, 1);
    json_encoder_end_object(&e);  // sticky syntax error
    json_encoder_flush(&e);
    testing_want_equal(t, json_encoder_err(&e), &json_err_syntax);
    testing_want_equal(t, bytes_buffer_string(&b), so_str("[1"));
}

static void test_indent(testing_t* t) {
    so_byte out[512];
    bytes_buffer b = bytes_fixed_buffer((so_bytes){out, 0, sizeof(out)});
    json_encoder e = json_new_encoder_indent(bytes_buffer_as_writer(&b), so_str("  "));

    json_encoder_begin_object(&e);
    json_encoder_cstr(&e, "a");
    json_encoder_int(&e, 1);
    json_encoder_cstr(&e, "b");
    json_encoder_begin_array(&e);
    json_encoder_int(&e, 2);
    json_encoder_int(&e, 3);
    json_encoder_end_array(&e);
    json_encoder_cstr(&e, "c");
    json_encoder_begin_object(&e);
    json_encoder_end_object(&e);
    json_encoder_cstr(&e, "d");
    json_encoder_begin_array(&e);
    json_encoder_end_array(&e);
    json_encoder_end_object(&e);
    json_encoder_flush(&e);

    so_string want = so_str(
        "{\n"
        "  \"a\": 1,\n"
        "  \"b\": [\n"
        "    2,\n"
        "    3\n"
        "  ],\n"
        "  \"c\": {},\n"
        "  \"d\": []\n"
        "}");
    testing_want_equal(t, json_encoder_err(&e), NULL);
    testing_want_equal(t, bytes_buffer_string(&b), want);

    // Output must be valid JSON accepted by json_decoder.
    json_decoder d = json_bytes_decoder(testing_allocator(t), bytes_buffer_bytes(&b));
    while (json_decoder_next(&d)) {
    }
    testing_want_equal(t, json_decoder_err(&d), NULL);
    json_decoder_free(&d);

    // Tab indentation.
    bytes_buffer_reset(&b);
    e = json_new_encoder_indent(bytes_buffer_as_writer(&b), so_str("\t"));
    json_encoder_begin_array(&e);
    json_encoder_begin_object(&e);
    json_encoder_cstr(&e, "k");
    json_encoder_bool(&e, true);
    json_encoder_end_object(&e);
    json_encoder_end_array(&e);
    json_encoder_flush(&e);
    testing_want_equal(t, json_encoder_err(&e), NULL);
    testing_want_equal(t, bytes_buffer_string(&b), so_str("[\n\t{\n\t\t\"k\": true\n\t}\n]"));

    // Empty containers and primitives stay compact.
    bytes_buffer_reset(&b);
    e = json_new_encoder_indent(bytes_buffer_as_writer(&b), so_str("  "));
    json_encoder_begin_object(&e);
    json_encoder_end_object(&e);
    json_encoder_flush(&e);
    testing_want_equal(t, bytes_buffer_string(&b), so_str("{}"));

    bytes_buffer_reset(&b);
    e = json_new_encoder_indent(bytes_buffer_as_writer(&b), so_str("  "));
    json_encoder_begin_array(&e);
    json_encoder_end_array(&e);
    json_encoder_flush(&e);
    testing_want_equal(t, bytes_buffer_string(&b), so_str("[]"));

    bytes_buffer_reset(&b);
    e = json_new_encoder_indent(bytes_buffer_as_writer(&b), so_str("  "));
    json_encoder_int(&e, 42);
    json_encoder_flush(&e);
    testing_want_equal(t, bytes_buffer_string(&b), so_str("42"));

    // Empty indent string behaves like json_new_encoder.
    bytes_buffer_reset(&b);
    e = json_new_encoder_indent(bytes_buffer_as_writer(&b), so_str(""));
    json_encoder_begin_object(&e);
    json_encoder_cstr(&e, "x");
    json_encoder_int(&e, 1);
    json_encoder_end_object(&e);
    json_encoder_flush(&e);
    testing_want_equal(t, bytes_buffer_string(&b), so_str("{\"x\":1}"));
}

static void test_panics(testing_t* t) {
    testing_want_panic(t, json_new_encoder((io_writer){0}));
    testing_want_panic(t, json_new_encoder_indent((io_writer){0}, so_str("  ")));
    testing_want_panic(t, json_new_encoder_indent(io_discard, so_str("  x")));
    testing_want_panic(t, json_new_encoder_indent(io_discard, so_str("\n")));
    json_encoder e = json_new_encoder(io_discard);
    testing_want_panic(t, json_encoder_cstr(&e, NULL));
}

static const testing_test tests[] = {
    {"primitives", test_primitives},
    {"strings", test_strings},
    {"containers", test_containers},
    {"indent", test_indent},
    {"long_output_roundtrip", test_long_output_roundtrip},
    {"errors", test_errors},
    {"writer_errors", test_writer_errors},
    {"panics", test_panics},
};

const testing_suite json_encoder_tests = {"json/encoder", tests, so_countof(tests)};
