#include "so/hex/hex.h"
#include "so/testing/testing.h"

// Test vectors come from Go's encoding/hex (see gen/hex).

typedef struct {
    so_string dec, enc;
} enc_case;
static const enc_case enc_cases[] = {
#include "so/hex/testdata/enc.inc"
};

typedef struct {
    so_string in, out;
    so_error* err;
} dec_case;
static const dec_case dec_cases[] = {
#include "so/hex/testdata/dec.inc"
};

static void test_lengths(testing_t* t) {
    testing_want_equal(t, hex_encoded_len(0), 0);
    testing_want_equal(t, hex_encoded_len(5), 10);
    testing_want_equal(t, hex_decoded_len(0), 0);
    testing_want_equal(t, hex_decoded_len(10), 5);
    testing_want_equal(t, hex_decoded_len(11), 5);
}

static void test_encode(testing_t* t) {
    so_byte buf[600];
    for (so_int i = 0; i < so_countof(enc_cases); i++) {
        testing_row(t, i);
        const enc_case* c = &enc_cases[i];
        memset(buf, 0xee, sizeof(buf));
        so_bytes dst = {buf, so_countof(buf), so_countof(buf)};
        so_int n = hex_encode(dst, so_string_bytes(c->dec));
        testing_want_equal(t, n, c->enc.len);
        testing_want_equal(t, so_bytes_string(so_slice(dst, 0, n)), c->enc);
        testing_want_equal(t, buf[n], 0xee);
    }
}

static void test_encode_to_string(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    for (so_int i = 0; i < so_countof(enc_cases); i++) {
        testing_row(t, i);
        const enc_case* c = &enc_cases[i];
        so_string s = hex_encode_to_string(a, so_string_bytes(c->dec));
        testing_want_equal(t, s, c->enc);
        mem_delete_string(a, s);
    }
}

// Decoding the encoded form gives back the original bytes.
static void test_decode_round_trip(testing_t* t) {
    so_byte buf[300];
    for (so_int i = 0; i < so_countof(enc_cases); i++) {
        testing_row(t, i);
        const enc_case* c = &enc_cases[i];
        so_bytes dst = {buf, so_countof(buf), so_countof(buf)};
        so_int n = -1;
        testing_want_equal(t, hex_decode(dst, so_string_bytes(c->enc), &n), NULL);
        testing_want_equal(t, so_bytes_string(so_slice(dst, 0, n)), c->dec);
    }
}

static void test_decode(testing_t* t) {
    so_byte buf[32];
    for (so_int i = 0; i < so_countof(dec_cases); i++) {
        testing_row(t, i);
        const dec_case* c = &dec_cases[i];
        memset(buf, 0xee, sizeof(buf));
        so_bytes dst = {buf, so_countof(buf), so_countof(buf)};
        so_int n = -1;
        testing_want_equal(t, hex_decode(dst, so_string_bytes(c->in), &n), c->err);
        testing_want_equal(t, so_bytes_string(so_slice(dst, 0, n)), c->out);
        testing_want_equal(t, buf[n], 0xee);

        // n may be NULL.
        testing_want_equal(t, hex_decode(dst, so_string_bytes(c->in), NULL), c->err);
    }
}

static void test_decode_string(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    for (so_int i = 0; i < so_countof(dec_cases); i++) {
        testing_row(t, i);
        const dec_case* c = &dec_cases[i];
        so_bytes out = {(so_byte*)"junk", 4, 4};
        testing_want_equal(t, hex_decode_string(a, c->in, &out), c->err);
        if (c->err == NULL) {
            testing_want_equal(t, so_bytes_string(out), c->out);
            mem_delete_slice(a, out);
        } else {
            // On error, out is empty and nothing is allocated (the testing
            // allocator would report a leak).
            testing_want_true(t, out.data == NULL);
            testing_want_equal(t, out.len, 0);
            testing_want_equal(t, out.cap, 0);
        }
    }
}

// counting_alloc counts the allocations made through it.
static void* counting_alloc(void* self, so_int size, so_int align) {
    (*(so_int*)self)++;
    return mem_system.alloc(mem_system.self, size, align);
}

// Nothing is allocated on error, not even temporarily: with an arena
// allocator, an allocation that is freed right away still uses up space.
static void test_decode_string_no_alloc(testing_t* t) {
    so_int count = 0;
    mem_allocator counting = mem_system;
    counting.self = &count;
    counting.alloc = counting_alloc;
    so_bytes out;
    testing_want_equal(t, hex_decode_string(&counting, so_str("abz0"), &out), &hex_err_invalid_byte);
    testing_want_equal(t, hex_decode_string(&counting, so_str("abc"), &out), &hex_err_length);
    testing_want_equal(t, count, 0);
}

static void test_short_dst(testing_t* t) {
    so_byte buf[8];
    so_bytes dst = {buf, so_countof(buf), so_countof(buf)};
    testing_want_panic(t, hex_encode(so_slice(dst, 0, 7), so_string_bytes(so_str("abcd"))));
    testing_want_panic(t, hex_decode(so_slice(dst, 0, 1), so_string_bytes(so_str("abcd")), NULL));
    // An odd-length input needs only hex_decoded_len bytes.
    testing_want_equal(t, hex_decode(so_slice(dst, 0, 2), so_string_bytes(so_str("abcde")), NULL), &hex_err_length);
}

static const testing_test tests[] = {
    {"lengths", test_lengths},
    {"encode", test_encode},
    {"encode_to_string", test_encode_to_string},
    {"decode_round_trip", test_decode_round_trip},
    {"decode", test_decode},
    {"decode_string", test_decode_string},
    {"decode_string_no_alloc", test_decode_string_no_alloc},
    {"short_dst", test_short_dst},
};

const testing_suite hex_tests = {"hex", tests, so_countof(tests)};
