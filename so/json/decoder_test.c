#include <limits.h>
#include "so/bytes/bytes.h"
#include "so/json/internal.h"
#include "so/json/json.h"
#include "so/testing/testing.h"

// chunk_reader hands back at most chunk bytes per read to exercise refill and
// compaction paths in the streaming decoder.
typedef struct {
    so_bytes data;
    so_int pos;
    so_int chunk;
    bool eof_with_last;  // return io_eof alongside the final non-empty chunk
} chunk_reader;

static so_error* chunk_read(void* self, so_bytes p, so_int* n) {
    chunk_reader* r = (chunk_reader*)self;
    if (r->pos >= r->data.len) {
        *n = 0;
        return &io_eof;
    }
    so_int rem = r->data.len - r->pos;
    so_int want = r->chunk < rem ? r->chunk : rem;
    if (p.len < want) want = p.len;
    memcpy(p.data, r->data.data + r->pos, (size_t)want);
    r->pos += want;
    *n = want;
    if (r->eof_with_last && r->pos >= r->data.len) {
        return &io_eof;
    }
    return NULL;
}

static io_reader chunk_as_reader(chunk_reader* r) {
    return (io_reader){.self = r, .read = chunk_read};
}

static so_error test_err_boom = errors_new("boom");

typedef struct {
    so_bytes prefix;
    so_int pos;
    so_error* err;
} err_reader;

static so_error* err_read(void* self, so_bytes p, so_int* n) {
    err_reader* r = (err_reader*)self;
    if (r->pos < r->prefix.len) {
        so_int rem = r->prefix.len - r->pos;
        so_int want = p.len < rem ? p.len : rem;
        memcpy(p.data, r->prefix.data + r->pos, (size_t)want);
        r->pos += want;
        *n = want;
        return NULL;
    }
    *n = 0;
    return r->err;
}

static so_error* empty_read(void* self, so_bytes p, so_int* n) {
    *n = 0;
    return NULL;
}

static void drain_decoder(json_decoder* d) {
    while (json_decoder_next(d)) {
    }
}

static void test_valid(testing_t* t) {
    static const struct {
        so_string in;
        bool valid;
    } cases[] = {
#include "so/json/testdata/valid.inc"
    };

    mem_allocator* a = testing_allocator(t);
    for (so_int i = 0; i < so_countof(cases); i++) {
        testing_row(t, i);
        so_bytes doc = so_string_bytes(cases[i].in);

        // Fixed (bytes) mode.
        json_decoder d = json_bytes_decoder(a, doc);
        drain_decoder(&d);
        testing_want_equal(t, json_decoder_err(&d) == NULL, cases[i].valid);
        json_decoder_free(&d);

        // Streaming mode with tiny chunks and small buffer.
        chunk_reader cr = {.data = doc, .chunk = 3};
        json_decoder sd = json_new_decoder_with(a, chunk_as_reader(&cr),
                                                (json_decoder_options){.buf_size = 16});
        drain_decoder(&sd);
        testing_want_equal(t, json_decoder_err(&sd) == NULL, cases[i].valid);
        json_decoder_free(&sd);
    }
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
    for (so_int i = 0; i < so_countof(cases); i++) {
        testing_row(t, i);
        so_bytes doc = so_string_bytes(cases[i].raw);

        // Bytes decoder.
        json_decoder d = json_bytes_decoder(a, doc);
        testing_want_true(t, json_decoder_next(&d));
        testing_want_equal(t, (int)json_decoder_kind(&d), (int)json_kind_string);
        testing_want_equal(t, json_decoder_str(&d), cases[i].decoded);
        testing_want_true(t, !json_decoder_next(&d));
        testing_want_equal(t, json_decoder_err(&d), NULL);
        json_decoder_free(&d);

        // Streaming decoder.
        chunk_reader cr = {.data = doc, .chunk = 5};
        json_decoder sd = json_new_decoder_with(a, chunk_as_reader(&cr),
                                                (json_decoder_options){.buf_size = 16});
        testing_want_true(t, json_decoder_next(&sd));
        testing_want_equal(t, (int)json_decoder_kind(&sd), (int)json_kind_string);
        testing_want_equal(t, json_decoder_str(&sd), cases[i].decoded);
        testing_want_true(t, !json_decoder_next(&sd));
        testing_want_equal(t, json_decoder_err(&sd), NULL);
        json_decoder_free(&sd);
    }
}

static void test_bytes_decoder_zero_alloc_and_immutability(testing_t* t) {
    // Plain document with no escapes must not allocate anything.
    mem_tracker tr = mem_new_tracker(testing_allocator(t));
    mem_allocator a = mem_tracker_as_allocator(&tr);

    so_string plain = so_str("{\"key\":\"value\",\"arr\":[1,true,null]}");
    json_decoder d = json_bytes_decoder(&a, so_string_bytes(plain));
    drain_decoder(&d);
    testing_want_equal(t, json_decoder_err(&d), NULL);
    json_decoder_free(&d);

    mem_stats st = mem_tracker_stats(&tr);
    testing_want_equal(t, st.mallocs, (uint64_t)0);

    // Document with escapes must not mutate the caller's bytes and must reuse scratch.
    so_byte buf[64];
    so_string src = so_str("[\"a\\nb\",\"c\\td\",\"longer\\u0041escaped\\nstring\"]");
    memcpy(buf, src.data, (size_t)src.len);
    so_bytes doc = {buf, src.len, src.len};

    d = json_bytes_decoder(&a, doc);
    testing_want_true(t, json_decoder_next(&d));  // [
    testing_want_true(t, json_decoder_next(&d));
    testing_want_equal(t, json_decoder_str(&d), so_str("a\nb"));
    testing_want_true(t, json_decoder_next(&d));
    testing_want_equal(t, json_decoder_str(&d), so_str("c\td"));
    testing_want_true(t, json_decoder_next(&d));
    testing_want_equal(t, json_decoder_str(&d), so_str("longerAescaped\nstring"));
    testing_want_true(t, json_decoder_next(&d));  // ]
    testing_want_true(t, !json_decoder_next(&d));
    testing_want_equal(t, json_decoder_err(&d), NULL);
    json_decoder_free(&d);

    // Original buffer must be untouched.
    testing_want_equal(t, so_bytes_string(doc), src);
    // All scratch allocations freed.
    st = mem_tracker_stats(&tr);
    testing_want_equal(t, st.alloc, (uint64_t)0);
}

static void test_numbers(testing_t* t) {
    static const struct {
        so_string raw;
        bool int_ok;
        int64_t i64;
        bool uint_ok;
        uint64_t u64;
        bool float_ok;
        uint64_t f64_bits;
    } cases[] = {
#include "so/json/testdata/numbers.inc"
    };

    mem_allocator* a = testing_allocator(t);
    for (so_int i = 0; i < so_countof(cases); i++) {
        testing_row(t, i);
        so_bytes doc = so_string_bytes(cases[i].raw);

        // int64
        json_decoder d = json_bytes_decoder(a, doc);
        testing_want_true(t, json_decoder_next(&d));
        testing_want_equal(t, (int)json_decoder_kind(&d), (int)json_kind_number);
        int64_t iv = json_decoder_int(&d);
        if (cases[i].int_ok) {
            testing_want_equal(t, json_decoder_err(&d), NULL);
            testing_want_equal(t, iv, cases[i].i64);
        } else {
            testing_want_equal(t, json_decoder_err(&d), &json_err_value);
            testing_want_equal(t, iv, (int64_t)0);
        }
        json_decoder_free(&d);

        // uint64
        d = json_bytes_decoder(a, doc);
        testing_want_true(t, json_decoder_next(&d));
        uint64_t uv = json_decoder_uint(&d);
        if (cases[i].uint_ok) {
            testing_want_equal(t, json_decoder_err(&d), NULL);
            testing_want_equal(t, uv, cases[i].u64);
        } else {
            testing_want_equal(t, json_decoder_err(&d), &json_err_value);
            testing_want_equal(t, uv, (uint64_t)0);
        }
        json_decoder_free(&d);

        // float64 (bit-exact comparison covers -0.0 and subnormals)
        d = json_bytes_decoder(a, doc);
        testing_want_true(t, json_decoder_next(&d));
        double fv = json_decoder_float(&d);
        if (cases[i].float_ok) {
            testing_want_equal(t, json_decoder_err(&d), NULL);
            uint64_t bits = 0;
            memcpy(&bits, &fv, sizeof(bits));
            testing_want_equal(t, bits, cases[i].f64_bits);
        } else {
            testing_want_equal(t, json_decoder_err(&d), &json_err_value);
            testing_want_true(t, fv == 0.0);
        }
        json_decoder_free(&d);
    }
}

static void test_tokens_and_depth(testing_t* t) {
    so_string src = so_str("{\"a\":[true,false,null,42,{\"b\":\"ok\"}]}");
    json_decoder d = json_bytes_decoder(testing_allocator(t), so_string_bytes(src));

    testing_want_equal(t, (int)json_decoder_kind(&d), (int)json_kind_invalid);
    testing_want_equal(t, json_decoder_depth(&d), (so_int)0);

    testing_want_true(t, json_decoder_next(&d));
    testing_want_equal(t, (int)json_decoder_kind(&d), (int)json_kind_obj_beg);
    testing_want_equal(t, json_decoder_depth(&d), (so_int)1);

    testing_want_true(t, json_decoder_next(&d));
    testing_want_equal(t, (int)json_decoder_kind(&d), (int)json_kind_string);
    testing_want_equal(t, json_decoder_str(&d), so_str("a"));
    testing_want_equal(t, json_decoder_depth(&d), (so_int)1);

    testing_want_true(t, json_decoder_next(&d));
    testing_want_equal(t, (int)json_decoder_kind(&d), (int)json_kind_arr_beg);
    testing_want_equal(t, json_decoder_depth(&d), (so_int)2);

    testing_want_true(t, json_decoder_next(&d));
    testing_want_equal(t, (int)json_decoder_kind(&d), (int)json_kind_bool);
    testing_want_equal(t, json_decoder_bool(&d), true);

    testing_want_true(t, json_decoder_next(&d));
    testing_want_equal(t, (int)json_decoder_kind(&d), (int)json_kind_bool);
    testing_want_equal(t, json_decoder_bool(&d), false);

    testing_want_true(t, json_decoder_next(&d));
    testing_want_equal(t, (int)json_decoder_kind(&d), (int)json_kind_null);

    testing_want_true(t, json_decoder_next(&d));
    testing_want_equal(t, (int)json_decoder_kind(&d), (int)json_kind_number);
    testing_want_equal(t, json_decoder_int(&d), (int64_t)42);

    testing_want_true(t, json_decoder_next(&d));
    testing_want_equal(t, (int)json_decoder_kind(&d), (int)json_kind_obj_beg);
    testing_want_equal(t, json_decoder_depth(&d), (so_int)3);

    testing_want_true(t, json_decoder_next(&d));
    testing_want_equal(t, json_decoder_str(&d), so_str("b"));

    testing_want_true(t, json_decoder_next(&d));
    testing_want_equal(t, json_decoder_str(&d), so_str("ok"));

    testing_want_true(t, json_decoder_next(&d));
    testing_want_equal(t, (int)json_decoder_kind(&d), (int)json_kind_obj_end);
    testing_want_equal(t, json_decoder_depth(&d), (so_int)2);

    testing_want_true(t, json_decoder_next(&d));
    testing_want_equal(t, (int)json_decoder_kind(&d), (int)json_kind_arr_end);
    testing_want_equal(t, json_decoder_depth(&d), (so_int)1);

    testing_want_true(t, json_decoder_next(&d));
    testing_want_equal(t, (int)json_decoder_kind(&d), (int)json_kind_obj_end);
    testing_want_equal(t, json_decoder_depth(&d), (so_int)0);

    testing_want_true(t, !json_decoder_next(&d));
    testing_want_equal(t, json_decoder_err(&d), NULL);
    json_decoder_free(&d);
}

static void test_skip(testing_t* t) {
    so_string src = so_str("{\"skip_obj\":{\"a\":[1,{\"b\":2}]},\"skip_arr\":[],\"skip_prim\":99,\"keep\":\"yes\"}");
    json_decoder d = json_bytes_decoder(testing_allocator(t), so_string_bytes(src));

    testing_want_true(t, json_decoder_next(&d));  // {
    so_string kept = {0};
    while (json_decoder_next(&d) && json_decoder_kind(&d) == json_kind_string) {
        so_string key = json_decoder_str(&d);
        if (so_string_eq(key, so_str("keep"))) {
            testing_want_true(t, json_decoder_next(&d));
            kept = json_decoder_str(&d);
            testing_want_equal(t, kept, so_str("yes"));
        } else {
            testing_want_true(t, json_decoder_next(&d));
            json_decoder_skip(&d);
        }
    }
    testing_want_equal(t, (int)json_decoder_kind(&d), (int)json_kind_obj_end);
    testing_want_true(t, !json_decoder_next(&d));
    testing_want_equal(t, json_decoder_err(&d), NULL);
    json_decoder_free(&d);

    // Skipping a truncated container reports syntax error.
    so_string trunc = so_str("{\"a\":[1,2");
    d = json_bytes_decoder(testing_allocator(t), so_string_bytes(trunc));
    testing_want_true(t, json_decoder_next(&d));
    json_decoder_skip(&d);
    testing_want_equal(t, json_decoder_err(&d), &json_err_syntax);
    json_decoder_free(&d);
}

static void test_invalid_utf8_and_surrogates(testing_t* t) {
    static const so_string bad[] = {
        so_str("\"\\uD800\""),         // lone high surrogate
        so_str("\"\\uDBFF\""),         // lone high surrogate
        so_str("\"\\uDC00\""),         // lone low surrogate
        so_str("\"\\uDFFF\""),         // lone low surrogate
        so_str("\"\\uDC00\\uD800\""),  // reversed surrogate pair
        so_str("\"\\uD800\\u0041\""),  // high surrogate + BMP
        so_str("\"\\uD800abc\""),      // high surrogate + plain ASCII
        so_str("\"\\uD800\\n\""),      // high surrogate + non-u escape
        so_str("\"\\uD800\\u123\""),   // truncated low surrogate
        so_str("\"\\uD800\\uZZZZ\""),  // invalid hex in low surrogate
        so_str("\"\xff\""),            // invalid raw UTF-8 byte
        so_str("\"\xc3\x28\""),        // invalid 2-byte UTF-8 sequence
        so_str("\"a\\n\xff\""),        // escape + invalid raw UTF-8
        so_str("\"\\\xff\""),          // backslash + invalid byte
        so_str("\"\\q\""),             // unknown escape
        so_str("\"\\u12\""),           // short \u escape
    };

    mem_allocator* a = testing_allocator(t);
    for (so_int i = 0; i < so_countof(bad); i++) {
        testing_row(t, i);
        json_decoder d = json_bytes_decoder(a, so_string_bytes(bad[i]));
        testing_want_true(t, !json_decoder_next(&d));
        testing_want_equal(t, json_decoder_err(&d), &json_err_value);
        json_decoder_free(&d);
    }

    // Raw U+2028 and U+2029 are valid UTF-8 and accepted.
    so_string ls_ps = so_str("\"\xe2\x80\xa8\xe2\x80\xa9\"");
    json_decoder d = json_bytes_decoder(a, so_string_bytes(ls_ps));
    testing_want_true(t, json_decoder_next(&d));
    testing_want_equal(t, json_decoder_str(&d), so_str("\xe2\x80\xa8\xe2\x80\xa9"));
    testing_want_true(t, !json_decoder_next(&d));
    testing_want_equal(t, json_decoder_err(&d), NULL);
    json_decoder_free(&d);
}

static void test_depth_limit(testing_t* t) {
    mem_allocator* a = testing_allocator(t);

    // Arrays: json_max_depth succeeds, json_max_depth + 1 fails.
    so_byte arr_ok[json_max_depth * 2];
    for (so_int i = 0; i < json_max_depth; i++) {
        arr_ok[i] = '[';
        arr_ok[json_max_depth * 2 - 1 - i] = ']';
    }
    json_decoder d = json_bytes_decoder(a, so_make_slice(so_bytes, arr_ok));
    drain_decoder(&d);
    testing_want_equal(t, json_decoder_err(&d), NULL);
    json_decoder_free(&d);

    so_byte arr_deep[(json_max_depth + 1) * 2];
    for (so_int i = 0; i < json_max_depth + 1; i++) {
        arr_deep[i] = '[';
        arr_deep[(json_max_depth + 1) * 2 - 1 - i] = ']';
    }
    d = json_bytes_decoder(a, so_make_slice(so_bytes, arr_deep));
    drain_decoder(&d);
    testing_want_equal(t, json_decoder_err(&d), &json_err_depth);
    json_decoder_free(&d);

    // Objects: json_max_depth + 1 fails.
    bytes_buffer obj = bytes_new_buffer(a);
    for (so_int i = 0; i < json_max_depth + 1; i++) {
        if (i > 0) bytes_buffer_write_string(&obj, so_str("\"a\":"));
        bytes_buffer_write_byte(&obj, '{');
    }
    for (so_int i = 0; i < json_max_depth + 1; i++) {
        bytes_buffer_write_byte(&obj, '}');
    }
    d = json_bytes_decoder(a, bytes_buffer_bytes(&obj));
    drain_decoder(&d);
    testing_want_equal(t, json_decoder_err(&d), &json_err_depth);
    json_decoder_free(&d);
    bytes_buffer_free(&obj);
}

static void test_kind_errors(testing_t* t) {
    mem_allocator* a = testing_allocator(t);

    // Calling int on a string sets json_err_kind and sticks.
    json_decoder d = json_bytes_decoder(a, so_string_bytes(so_str("[\"hi\",1]")));
    testing_want_true(t, json_decoder_next(&d));  // [
    testing_want_true(t, json_decoder_next(&d));  // "hi"
    testing_want_equal(t, json_decoder_int(&d), (int64_t)0);
    testing_want_equal(t, json_decoder_err(&d), &json_err_kind);
    // Subsequent calls stay stuck on json_err_kind.
    testing_want_true(t, !json_decoder_next(&d));
    testing_want_equal(t, json_decoder_str(&d), so_str(""));
    testing_want_equal(t, json_decoder_err(&d), &json_err_kind);
    json_decoder_free(&d);

    // Calling str/uint/float/bool on wrong kinds.
    d = json_bytes_decoder(a, so_string_bytes(so_str("null")));
    testing_want_true(t, json_decoder_next(&d));
    testing_want_equal(t, json_decoder_bool(&d), false);
    testing_want_equal(t, json_decoder_err(&d), &json_err_kind);
    json_decoder_free(&d);

    d = json_bytes_decoder(a, so_string_bytes(so_str("true")));
    testing_want_true(t, json_decoder_next(&d));
    testing_want_equal(t, json_decoder_uint(&d), (uint64_t)0);
    testing_want_equal(t, json_decoder_err(&d), &json_err_kind);
    json_decoder_free(&d);

    d = json_bytes_decoder(a, so_string_bytes(so_str("true")));
    testing_want_true(t, json_decoder_next(&d));
    testing_want_true(t, json_decoder_float(&d) == 0.0);
    testing_want_equal(t, json_decoder_err(&d), &json_err_kind);
    json_decoder_free(&d);
}

static void test_stream_buffer_sizing(testing_t* t) {
    static const struct {
        so_int buf_size;
        so_int max_tok;
        so_int want_min;
        so_int want_max;
    } cases[] = {
        {16, 100, 16, 101},
        {64, 4096, 64, 4097},
        {101, 100, 101, 101},
        {4096, 100, 4096, 4096},
        {1, 1, 17, 17},
        {0, 0, 4096, json_max_token_size + 1},
    };

    chunk_reader cr = {0};
    for (so_int i = 0; i < so_countof(cases); i++) {
        testing_row(t, i);
        json__buf b = json__buf_stream(testing_allocator(t), chunk_as_reader(&cr),
                                       cases[i].buf_size, cases[i].max_tok);
        testing_want_equal(t, b.min_size, cases[i].want_min);
        testing_want_equal(t, b.max_size, cases[i].want_max);
    }
}

static void test_stream_limits_and_errors(testing_t* t) {
    mem_allocator* a = testing_allocator(t);

    // String exactly at max_token_size (32) succeeds; 33 fails with json_err_too_long.
    so_byte s32[34];
    s32[0] = '"';
    memset(s32 + 1, 'a', 32);
    s32[33] = '"';
    chunk_reader cr = {.data = so_make_slice(so_bytes, s32), .chunk = 7, .eof_with_last = true};
    json_decoder d = json_new_decoder_with(a, chunk_as_reader(&cr),
                                           (json_decoder_options){.buf_size = 16, .max_token_size = 32});
    testing_want_true(t, json_decoder_next(&d));
    testing_want_equal(t, json_decoder_str(&d).len, (so_int)32);
    testing_want_true(t, !json_decoder_next(&d));
    testing_want_equal(t, json_decoder_err(&d), NULL);
    json_decoder_free(&d);
    json_decoder_free(&d);  // double free is safe

    so_byte s33[35];
    s33[0] = '"';
    memset(s33 + 1, 'a', 33);
    s33[34] = '"';
    cr = (chunk_reader){.data = so_make_slice(so_bytes, s33), .chunk = 7};
    d = json_new_decoder_with(a, chunk_as_reader(&cr),
                              (json_decoder_options){.buf_size = 16, .max_token_size = 32});
    testing_want_true(t, !json_decoder_next(&d));
    testing_want_equal(t, json_decoder_err(&d), &json_err_too_long);
    json_decoder_free(&d);

    // Number exceeding max_token_size fails with json_err_too_long (not truncated success).
    so_byte num33[33];
    memset(num33, '9', 33);
    cr = (chunk_reader){.data = so_make_slice(so_bytes, num33), .chunk = 5};
    d = json_new_decoder_with(a, chunk_as_reader(&cr),
                              (json_decoder_options){.buf_size = 16, .max_token_size = 32});
    testing_want_true(t, !json_decoder_next(&d));
    testing_want_equal(t, json_decoder_err(&d), &json_err_too_long);
    json_decoder_free(&d);

    // Read error during string outranks syntax error.
    err_reader er = {.prefix = so_string_bytes(so_str("\"hello")), .err = &test_err_boom};
    d = json_new_decoder(a, (io_reader){.self = &er, .read = err_read});
    testing_want_true(t, !json_decoder_next(&d));
    testing_want_equal(t, json_decoder_err(&d), &test_err_boom);
    json_decoder_free(&d);

    // Read error during number fails with the read error (not truncated number).
    er = (err_reader){.prefix = so_string_bytes(so_str("12345")), .err = &test_err_boom};
    d = json_new_decoder(a, (io_reader){.self = &er, .read = err_read});
    testing_want_true(t, !json_decoder_next(&d));
    testing_want_equal(t, json_decoder_err(&d), &test_err_boom);
    json_decoder_free(&d);

    // Broken reader returning (0, NULL) repeatedly fails with io_err_no_progress.
    d = json_new_decoder(a, (io_reader){.self = NULL, .read = empty_read});
    testing_want_true(t, !json_decoder_next(&d));
    testing_want_equal(t, json_decoder_err(&d), &io_err_no_progress);
    json_decoder_free(&d);
}

static void test_panics(testing_t* t) {
    chunk_reader cr = {0};
    mem_allocator* a = testing_allocator(t);

    testing_want_panic(t, json_bytes_decoder(NULL, (so_bytes){0}));
    testing_want_panic(t, json_new_decoder(NULL, chunk_as_reader(&cr)));
    testing_want_panic(t, json_new_decoder(a, (io_reader){0}));
    testing_want_panic(t, json_new_decoder_with(a, chunk_as_reader(&cr), (json_decoder_options){.buf_size = -1}));
    testing_want_panic(t, json_new_decoder_with(a, chunk_as_reader(&cr), (json_decoder_options){.max_token_size = -1}));
}

static const testing_test tests[] = {
    {"valid", test_valid},
    {"strings", test_strings},
    {"bytes_decoder_zero_alloc_and_immutability", test_bytes_decoder_zero_alloc_and_immutability},
    {"numbers", test_numbers},
    {"tokens_and_depth", test_tokens_and_depth},
    {"skip", test_skip},
    {"invalid_utf8_and_surrogates", test_invalid_utf8_and_surrogates},
    {"depth_limit", test_depth_limit},
    {"kind_errors", test_kind_errors},
    {"stream_buffer_sizing", test_stream_buffer_sizing},
    {"stream_limits_and_errors", test_stream_limits_and_errors},
    {"panics", test_panics},
};

const testing_suite json_decoder_tests = {"json/decoder", tests, so_countof(tests)};
