#include "so/crand/crand.h"
#include "so/testing/testing.h"

static bool is_base32(so_byte c) {
    return (c >= 'A' && c <= 'Z') || (c >= '2' && c <= '7');
}

static void test_read(testing_t* t) {
    // 64 zero bytes stay all zero with probability 2^-512.
    so_byte buf[64] = {0};
    crand_read(so_make_slice(so_bytes, buf));
    bool nonzero = false;
    for (so_int i = 0; i < so_countof(buf); i++) nonzero |= buf[i] != 0;
    testing_want_true(t, nonzero);

    // Two reads differ.
    so_byte buf2[64] = {0};
    crand_read(so_make_slice(so_bytes, buf2));
    testing_want_true(t, memcmp(buf, buf2, sizeof(buf)) != 0);
}

static void test_read_empty(testing_t* t) {
    crand_read((so_bytes){0});
    testing_want_true(t, true);
}

static void test_read_partial(testing_t* t) {
    // Only b.len bytes are written.
    so_byte buf[16];
    memset(buf, 0xee, sizeof(buf));
    crand_read(so_slice(so_make_slice(so_bytes, buf), 0, 8));
    for (so_int i = 8; i < so_countof(buf); i++) testing_want_equal(t, buf[i], 0xee);
}

static void test_read_large(testing_t* t) {
    // getentropy reads at most 256 bytes per call.
    static so_byte buf[1000];
    memset(buf, 0, sizeof(buf));
    crand_read(so_make_slice(so_bytes, buf));
    // The last 64 bytes are all zero with probability 2^-512.
    bool nonzero = false;
    for (so_int i = so_countof(buf) - 64; i < so_countof(buf); i++) nonzero |= buf[i] != 0;
    testing_want_true(t, nonzero);
}

static void test_text(testing_t* t) {
    so_byte buf[crand_text_len];
    so_byte prev[crand_text_len] = {0};
    for (so_int i = 0; i < 10; i++) {
        testing_row(t, i);
        so_string s = crand_text(so_make_slice(so_bytes, buf));
        testing_want_equal(t, s.len, crand_text_len);
        testing_want_true(t, s.data == buf);
        for (so_int j = 0; j < s.len; j++) testing_want_true(t, is_base32(s.data[j]));
        testing_want_true(t, memcmp(buf, prev, sizeof(buf)) != 0);
        memcpy(prev, buf, sizeof(buf));
    }
}

static void test_text_alphabet(testing_t* t) {
    // 200 texts give 5200 characters; each of the 32 is missing from them
    // with probability (31/32)^5200, about 1e-72.
    bool seen[256] = {0};
    so_byte buf[crand_text_len];
    for (so_int i = 0; i < 200; i++) {
        so_string s = crand_text(so_make_slice(so_bytes, buf));
        for (so_int j = 0; j < s.len; j++) seen[s.data[j]] = true;
    }
    so_int n = 0;
    for (so_int c = 0; c < 256; c++) {
        if (seen[c]) {
            n++;
            testing_want_true(t, is_base32((so_byte)c));
        }
    }
    testing_want_equal(t, n, 32);
}

static void test_text_buffer(testing_t* t) {
    // A longer buffer gets exactly crand_text_len characters.
    so_byte buf[40];
    memset(buf, 0xee, sizeof(buf));
    so_string s = crand_text(so_make_slice(so_bytes, buf));
    testing_want_equal(t, s.len, crand_text_len);
    testing_want_equal(t, buf[crand_text_len], 0xee);

    // A shorter one panics.
    testing_want_panic(t, crand_text(so_slice(so_make_slice(so_bytes, buf), 0, 0)));
    testing_want_panic(t, crand_text(so_slice(so_make_slice(so_bytes, buf), 0, crand_text_len - 1)));
}

static const testing_test tests[] = {
    {"read", test_read},
    {"read_empty", test_read_empty},
    {"read_partial", test_read_partial},
    {"read_large", test_read_large},
    {"text", test_text},
    {"text_alphabet", test_text_alphabet},
    {"text_buffer", test_text_buffer},
};

const testing_suite crand_tests = {"crand", tests, so_countof(tests)};
