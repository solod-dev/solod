#include "so/hex/hex.h"
#include "so/sha256/sha256.h"
#include "so/strings/strings.h"
#include "so/testing/testing.h"

typedef struct sum_case {
    so_string in;
    so_string want;
} sum_case;

static const sum_case sum_cases[] = {
#include "so/sha256/testdata/sum.inc"
};

static so_string hex_digest(so_bytes sum, so_byte out[sha256_size * 2]) {
    so_bytes dst = {out, sha256_size * 2, sha256_size * 2};
    so_int n = hex_encode(dst, sum);
    return so_bytes_string(so_slice(dst, 0, n));
}

static void test_sum256(testing_t* t) {
    so_byte buf[sha256_size];
    so_byte hex_buf[sha256_size * 2];
    so_bytes dst = so_make_slice(so_bytes, buf);
    for (so_int i = 0; i < so_countof(sum_cases); i++) {
        testing_row(t, i);
        so_bytes sum = sha256_sum256(dst, so_string_bytes(sum_cases[i].in));
        testing_want_equal(t, sum.len, sha256_size);
        testing_want_equal(t, hex_digest(sum, hex_buf), sum_cases[i].want);
    }
}

static void test_streaming(testing_t* t) {
    // Feed each golden vector in varied chunk sizes to exercise partial blocks,
    // full-block fast paths, and multi-block writes.
    static const so_int chunks[] = {1, 7, 13, 64, 65};
    so_byte buf[sha256_size];
    so_byte hex_buf[sha256_size * 2];
    so_bytes dst = so_make_slice(so_bytes, buf);

    for (so_int i = 0; i < so_countof(sum_cases); i++) {
        testing_row(t, i);
        so_bytes in = so_string_bytes(sum_cases[i].in);
        for (so_int c = 0; c < so_countof(chunks); c++) {
            so_int step = chunks[c];
            sha256_digest d = sha256_new();
            for (so_int off = 0; off < in.len; off += step) {
                so_int end = off + step < in.len ? off + step : in.len;
                sha256_digest_write(&d, so_slice(in, off, end));
            }
            so_bytes sum = sha256_digest_sum(&d, dst);
            testing_want_equal(t, hex_digest(sum, hex_buf), sum_cases[i].want);
        }
    }
}

static void test_sum_non_destructive(testing_t* t) {
    so_byte buf[sha256_size];
    so_byte hex_buf[sha256_size * 2];
    so_bytes dst = so_make_slice(so_bytes, buf);

    sha256_digest d = sha256_new();
    sha256_digest_write(&d, so_string_bytes(so_str("abc")));
    // First sum must match "abc".
    so_bytes s1 = sha256_digest_sum(&d, dst);
    testing_want_equal(t, hex_digest(s1, hex_buf),
                       so_str("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    // Second sum without more writes must give the exact same result.
    so_bytes s2 = sha256_digest_sum(&d, dst);
    testing_want_equal(t, hex_digest(s2, hex_buf),
                       so_str("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    // Writing more after sum continues cleanly.
    sha256_digest_write(&d, so_string_bytes(so_str("def")));
    so_bytes s3 = sha256_digest_sum(&d, dst);
    so_byte want_buf[sha256_size];
    so_byte want_hex[sha256_size * 2];
    so_bytes want = sha256_sum256(so_make_slice(so_bytes, want_buf), so_string_bytes(so_str("abcdef")));
    testing_want_equal(t, hex_digest(s3, hex_buf), hex_digest(want, want_hex));
}

static void test_reset_and_copy(testing_t* t) {
    so_byte b1[sha256_size], b2[sha256_size];
    so_byte h1[sha256_size * 2], h2[sha256_size * 2];
    so_bytes d1_dst = so_make_slice(so_bytes, b1);
    so_bytes d2_dst = so_make_slice(so_bytes, b2);

    // Copying a digest clones its state independently.
    sha256_digest a = sha256_new();
    sha256_digest_write(&a, so_string_bytes(so_str("hello ")));
    sha256_digest b = a;
    sha256_digest_write(&a, so_string_bytes(so_str("world")));
    sha256_digest_write(&b, so_string_bytes(so_str("solod")));

    so_bytes sa = sha256_digest_sum(&a, d1_dst);
    so_bytes sb = sha256_digest_sum(&b, d2_dst);
    so_byte wa[sha256_size], wb[sha256_size];
    so_byte wha[sha256_size * 2], whb[sha256_size * 2];
    testing_want_equal(t, hex_digest(sa, h1),
                       hex_digest(sha256_sum256(so_make_slice(so_bytes, wa), so_string_bytes(so_str("hello world"))), wha));
    testing_want_equal(t, hex_digest(sb, h2),
                       hex_digest(sha256_sum256(so_make_slice(so_bytes, wb), so_string_bytes(so_str("hello solod"))), whb));

    // Resetting restores the initial state.
    sha256_digest_reset(&a);
    sha256_digest_write(&a, so_string_bytes(so_str("abc")));
    testing_want_equal(t, hex_digest(sha256_digest_sum(&a, d1_dst), h1),
                       so_str("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));

    // Resetting a zero-initialized digest also makes it usable.
    sha256_digest z = {0};
    sha256_digest_reset(&z);
    testing_want_equal(t, hex_digest(sha256_digest_sum(&z, d1_dst), h1),
                       so_str("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
}

static void test_writer(testing_t* t) {
    sha256_digest d = sha256_new();
    strings_reader r = strings_new_reader(so_str("The quick brown fox jumps over the lazy dog"));
    int64_t n = 0;
    so_error* err = io_copy(sha256_digest_as_writer(&d), strings_reader_as_reader(&r), &n);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, n, 43);

    so_byte buf[sha256_size];
    so_byte hex_buf[sha256_size * 2];
    so_bytes sum = sha256_digest_sum(&d, so_make_slice(so_bytes, buf));
    testing_want_equal(t, hex_digest(sum, hex_buf),
                       so_str("d7a8fbb307d7809469ca9abcb0082e4f8d5651e46d3cdb762d02d0bf37c9e592"));
}

static void test_algo(testing_t* t) {
    hash_algo_check(&sha256_algo);
    testing_want_equal(t, sha256_algo.size, sha256_size);
    testing_want_equal(t, sha256_algo.block_size, sha256_block_size);
    testing_want_equal(t, sha256_algo.state_size, (so_int)sizeof(sha256_digest));

    so_byte buf[sha256_size];
    so_byte hex_buf[sha256_size * 2];
    so_bytes dst = so_make_slice(so_bytes, buf);

    hash_state state;
    for (so_int i = 0; i < so_countof(sum_cases); i++) {
        testing_row(t, i);
        sha256_algo.init(&state);
        so_bytes in = so_string_bytes(sum_cases[i].in);
        so_int mid = in.len / 2;
        sha256_algo.write(&state, so_slice(in, 0, mid));
        sha256_algo.write(&state, so_slice(in, mid, in.len));
        so_bytes sum = sha256_algo.sum(&state, dst);
        testing_want_equal(t, sum.len, sha256_size);
        testing_want_equal(t, hex_digest(sum, hex_buf), sum_cases[i].want);
    }
}

static void test_large(testing_t* t) {
    // NIST FIPS 180-4 long message: one million 'a' bytes.
    so_byte chunk[1000];
    for (so_int i = 0; i < so_countof(chunk); i++) chunk[i] = 'a';

    sha256_digest d = sha256_new();
    for (so_int i = 0; i < 1000; i++) {
        sha256_digest_write(&d, so_make_slice(so_bytes, chunk));
    }
    so_byte buf[sha256_size];
    so_byte hex_buf[sha256_size * 2];
    so_bytes sum = sha256_digest_sum(&d, so_make_slice(so_bytes, buf));
    testing_want_equal(t, hex_digest(sum, hex_buf),
                       so_str("cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"));
}

static void test_dst_bounds(testing_t* t) {
    // Empty / NULL input slice is valid.
    so_byte buf[sha256_size + 4];
    for (so_int i = 0; i < so_countof(buf); i++) buf[i] = 0xAA;
    so_bytes sum = sha256_sum256(so_make_slice(so_bytes, buf), (so_bytes){0});
    testing_want_equal(t, sum.len, sha256_size);
    // Trailing bytes past sha256_size are untouched.
    for (so_int i = sha256_size; i < so_countof(buf); i++) {
        testing_want_equal(t, buf[i], (so_byte)0xAA);
    }

    // Short destination panics.
    so_byte small[sha256_size - 1];
    so_bytes short_dst = so_make_slice(so_bytes, small);
    testing_want_panic(t, sha256_sum256(short_dst, (so_bytes){0}));

    sha256_digest d = sha256_new();
    testing_want_panic(t, sha256_digest_sum(&d, short_dst));
}

static const testing_test tests[] = {
    {"sum256", test_sum256},
    {"streaming", test_streaming},
    {"sum_non_destructive", test_sum_non_destructive},
    {"reset_and_copy", test_reset_and_copy},
    {"writer", test_writer},
    {"algo", test_algo},
    {"large", test_large},
    {"dst_bounds", test_dst_bounds},
};

const testing_suite sha256_tests = {"sha256", tests, so_countof(tests)};
