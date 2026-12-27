#include "so/hex/hex.h"
#include "so/sha512/sha512.h"
#include "so/strings/strings.h"
#include "so/testing/testing.h"

typedef struct sum_case {
    so_string in;
    so_string want512;
    so_string want384;
} sum_case;

static const sum_case sum_cases[] = {
#include "so/sha512/testdata/sum.inc"
};

static so_string hex_digest(so_bytes sum, so_byte out[sha512_size * 2]) {
    so_bytes dst = {out, sha512_size * 2, sha512_size * 2};
    so_int n = hex_encode(dst, sum);
    return so_bytes_string(so_slice(dst, 0, n));
}

static void test_sum(testing_t* t) {
    so_byte buf512[sha512_size];
    so_byte buf384[sha512_size384];
    so_byte hex_buf[sha512_size * 2];
    so_bytes dst512 = so_make_slice(so_bytes, buf512);
    so_bytes dst384 = so_make_slice(so_bytes, buf384);

    for (so_int i = 0; i < so_countof(sum_cases); i++) {
        testing_row(t, i);
        so_bytes in = so_string_bytes(sum_cases[i].in);

        so_bytes s512 = sha512_sum512(dst512, in);
        testing_want_equal(t, s512.len, sha512_size);
        testing_want_equal(t, hex_digest(s512, hex_buf), sum_cases[i].want512);

        so_bytes s384 = sha512_sum384(dst384, in);
        testing_want_equal(t, s384.len, sha512_size384);
        testing_want_equal(t, hex_digest(s384, hex_buf), sum_cases[i].want384);
    }
}

static void test_streaming(testing_t* t) {
    // Feed each golden vector in varied chunk sizes to exercise partial blocks,
    // full-block fast paths, and multi-block writes.
    static const so_int chunks[] = {1, 7, 29, 128, 129};
    so_byte buf[sha512_size];
    so_byte hex_buf[sha512_size * 2];
    so_bytes dst = so_make_slice(so_bytes, buf);

    for (so_int i = 0; i < so_countof(sum_cases); i++) {
        testing_row(t, i);
        so_bytes in = so_string_bytes(sum_cases[i].in);
        for (so_int c = 0; c < so_countof(chunks); c++) {
            so_int step = chunks[c];
            sha512_digest d512 = sha512_new();
            sha512_digest d384 = sha512_new384();
            for (so_int off = 0; off < in.len; off += step) {
                so_int end = off + step < in.len ? off + step : in.len;
                so_bytes chunk = so_slice(in, off, end);
                sha512_digest_write(&d512, chunk);
                sha512_digest_write(&d384, chunk);
            }
            so_bytes s512 = sha512_digest_sum(&d512, dst);
            testing_want_equal(t, s512.len, sha512_size);
            testing_want_equal(t, hex_digest(s512, hex_buf), sum_cases[i].want512);

            so_bytes s384 = sha512_digest_sum(&d384, dst);
            testing_want_equal(t, s384.len, sha512_size384);
            testing_want_equal(t, hex_digest(s384, hex_buf), sum_cases[i].want384);
        }
    }
}

static void test_sum_non_destructive(testing_t* t) {
    so_byte buf[sha512_size];
    so_byte hex_buf[sha512_size * 2];
    so_bytes dst = so_make_slice(so_bytes, buf);

    sha512_digest d = sha512_new();
    sha512_digest_write(&d, so_string_bytes(so_str("abc")));
    so_string want_abc = so_str(
        "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a"
        "2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f");
    testing_want_equal(t, hex_digest(sha512_digest_sum(&d, dst), hex_buf), want_abc);
    testing_want_equal(t, hex_digest(sha512_digest_sum(&d, dst), hex_buf), want_abc);

    // Writing more after sum continues cleanly.
    sha512_digest_write(&d, so_string_bytes(so_str("def")));
    so_byte want_buf[sha512_size];
    so_byte want_hex[sha512_size * 2];
    so_bytes want = sha512_sum512(so_make_slice(so_bytes, want_buf), so_string_bytes(so_str("abcdef")));
    testing_want_equal(t, hex_digest(sha512_digest_sum(&d, dst), hex_buf), hex_digest(want, want_hex));

    // Same for SHA-384.
    sha512_digest d384 = sha512_new384();
    sha512_digest_write(&d384, so_string_bytes(so_str("abc")));
    so_string want_abc384 = so_str(
        "cb00753f45a35e8bb5a03d699ac65007272c32ab0eded163"
        "1a8b605a43ff5bed8086072ba1e7cc2358baeca134c825a7");
    testing_want_equal(t, hex_digest(sha512_digest_sum(&d384, dst), hex_buf), want_abc384);
    sha512_digest_write(&d384, so_string_bytes(so_str("def")));
    so_bytes want384 = sha512_sum384(so_make_slice(so_bytes, want_buf), so_string_bytes(so_str("abcdef")));
    testing_want_equal(t, hex_digest(sha512_digest_sum(&d384, dst), hex_buf), hex_digest(want384, want_hex));
}

static void test_reset_and_copy(testing_t* t) {
    so_byte b1[sha512_size], b2[sha512_size];
    so_byte h1[sha512_size * 2], h2[sha512_size * 2];
    so_bytes d1_dst = so_make_slice(so_bytes, b1);
    so_bytes d2_dst = so_make_slice(so_bytes, b2);

    // Copying a digest clones its state independently.
    sha512_digest a = sha512_new();
    sha512_digest_write(&a, so_string_bytes(so_str("hello ")));
    sha512_digest b = a;
    sha512_digest_write(&a, so_string_bytes(so_str("world")));
    sha512_digest_write(&b, so_string_bytes(so_str("solod")));

    so_byte wa[sha512_size], wb[sha512_size];
    so_byte wha[sha512_size * 2], whb[sha512_size * 2];
    testing_want_equal(t, hex_digest(sha512_digest_sum(&a, d1_dst), h1),
                       hex_digest(sha512_sum512(so_make_slice(so_bytes, wa), so_string_bytes(so_str("hello world"))), wha));
    testing_want_equal(t, hex_digest(sha512_digest_sum(&b, d2_dst), h2),
                       hex_digest(sha512_sum512(so_make_slice(so_bytes, wb), so_string_bytes(so_str("hello solod"))), whb));

    // Resetting restores the initial state and preserves the variant.
    sha512_digest_reset(&a);
    sha512_digest_write(&a, so_string_bytes(so_str("abc")));
    testing_want_equal(t, hex_digest(sha512_digest_sum(&a, d1_dst), h1),
                       so_str("ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a"
                              "2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f"));

    sha512_digest c = sha512_new384();
    sha512_digest_write(&c, so_string_bytes(so_str("noise")));
    sha512_digest_reset(&c);
    sha512_digest_write(&c, so_string_bytes(so_str("abc")));
    so_bytes sc = sha512_digest_sum(&c, d1_dst);
    testing_want_equal(t, sc.len, sha512_size384);
    testing_want_equal(t, hex_digest(sc, h1),
                       so_str("cb00753f45a35e8bb5a03d699ac65007272c32ab0eded163"
                              "1a8b605a43ff5bed8086072ba1e7cc2358baeca134c825a7"));

    // Resetting or summing a zero-initialized digest panics.
    sha512_digest z = {0};
    testing_want_panic(t, sha512_digest_reset(&z));
    testing_want_panic(t, sha512_digest_sum(&z, d1_dst));
}

static void test_writer(testing_t* t) {
    sha512_digest d512 = sha512_new();
    strings_reader r1 = strings_new_reader(so_str("The quick brown fox jumps over the lazy dog"));
    int64_t n = 0;
    so_error* err = io_copy(sha512_digest_as_writer(&d512), strings_reader_as_reader(&r1), &n);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, n, 43);

    so_byte buf[sha512_size];
    so_byte hex_buf[sha512_size * 2];
    so_bytes s512 = sha512_digest_sum(&d512, so_make_slice(so_bytes, buf));
    testing_want_equal(t, hex_digest(s512, hex_buf),
                       so_str("07e547d9586f6a73f73fbac0435ed76951218fb7d0c8d788a309d785436bbb64"
                              "2e93a252a954f23912547d1e8a3b5ed6e1bfd7097821233fa0538f3db854fee6"));

    sha512_digest d384 = sha512_new384();
    strings_reader r2 = strings_new_reader(so_str("The quick brown fox jumps over the lazy dog"));
    err = io_copy(sha512_digest_as_writer(&d384), strings_reader_as_reader(&r2), &n);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, n, 43);

    so_bytes s384 = sha512_digest_sum(&d384, so_make_slice(so_bytes, buf));
    testing_want_equal(t, s384.len, sha512_size384);
    testing_want_equal(t, hex_digest(s384, hex_buf),
                       so_str("ca737f1014a48f4c0b6dd43cb177b0afd9e5169367544c49"
                              "4011e3317dbf9a509cb1e5dc1e85a941bbee3d7f2afbc9b1"));
}

static void test_algo(testing_t* t) {
    hash_algo_check(&sha512_algo);
    testing_want_equal(t, sha512_algo.size, sha512_size);
    testing_want_equal(t, sha512_algo.block_size, sha512_block_size);
    testing_want_equal(t, sha512_algo.state_size, (so_int)sizeof(sha512_digest));

    hash_algo_check(&sha512_algo384);
    testing_want_equal(t, sha512_algo384.size, sha512_size384);
    testing_want_equal(t, sha512_algo384.block_size, sha512_block_size);
    testing_want_equal(t, sha512_algo384.state_size, (so_int)sizeof(sha512_digest));

    so_byte buf[sha512_size];
    so_byte hex_buf[sha512_size * 2];
    so_bytes dst = so_make_slice(so_bytes, buf);

    hash_state s512, s384;
    for (so_int i = 0; i < so_countof(sum_cases); i++) {
        testing_row(t, i);
        so_bytes in = so_string_bytes(sum_cases[i].in);
        so_int mid = in.len / 2;

        sha512_algo.init(&s512);
        sha512_algo.write(&s512, so_slice(in, 0, mid));
        sha512_algo.write(&s512, so_slice(in, mid, in.len));
        so_bytes sum = sha512_algo.sum(&s512, dst);
        testing_want_equal(t, sum.len, sha512_size);
        testing_want_equal(t, hex_digest(sum, hex_buf), sum_cases[i].want512);

        sha512_algo384.init(&s384);
        sha512_algo384.write(&s384, so_slice(in, 0, mid));
        sha512_algo384.write(&s384, so_slice(in, mid, in.len));
        so_bytes sum384 = sha512_algo384.sum(&s384, dst);
        testing_want_equal(t, sum384.len, sha512_size384);
        testing_want_equal(t, hex_digest(sum384, hex_buf), sum_cases[i].want384);
    }
}

static void test_large(testing_t* t) {
    // NIST FIPS 180-4 long message: one million 'a' bytes.
    so_byte chunk[1000];
    for (so_int i = 0; i < so_countof(chunk); i++) chunk[i] = 'a';

    sha512_digest d512 = sha512_new();
    sha512_digest d384 = sha512_new384();
    for (so_int i = 0; i < 1000; i++) {
        so_bytes p = so_make_slice(so_bytes, chunk);
        sha512_digest_write(&d512, p);
        sha512_digest_write(&d384, p);
    }

    so_byte buf[sha512_size];
    so_byte hex_buf[sha512_size * 2];
    so_bytes dst = so_make_slice(so_bytes, buf);
    testing_want_equal(t, hex_digest(sha512_digest_sum(&d512, dst), hex_buf),
                       so_str("e718483d0ce769644e2e42c7bc15b4638e1f98b13b2044285632a803afa973eb"
                              "de0ff244877ea60a4cb0432ce577c31beb009c5c2c49aa2e4eadb217ad8cc09b"));
    testing_want_equal(t, hex_digest(sha512_digest_sum(&d384, dst), hex_buf),
                       so_str("9d0e1809716474cb086e834e310a4a1ced149e9c00f24852"
                              "7972cec5704c2a5b07b8b3dc38ecc4ebae97ddd87f3d8985"));
}

static void test_dst_bounds(testing_t* t) {
    // Empty / NULL input slice is valid, and trailing bytes stay untouched.
    so_byte buf[sha512_size + 4];
    for (so_int i = 0; i < so_countof(buf); i++) buf[i] = 0xAA;
    so_bytes s512 = sha512_sum512(so_make_slice(so_bytes, buf), (so_bytes){0});
    testing_want_equal(t, s512.len, sha512_size);
    for (so_int i = sha512_size; i < so_countof(buf); i++) {
        testing_want_equal(t, buf[i], (so_byte)0xAA);
    }

    for (so_int i = 0; i < so_countof(buf); i++) buf[i] = 0xBB;
    so_bytes s384 = sha512_sum384(so_make_slice(so_bytes, buf), (so_bytes){0});
    testing_want_equal(t, s384.len, sha512_size384);
    for (so_int i = sha512_size384; i < so_countof(buf); i++) {
        testing_want_equal(t, buf[i], (so_byte)0xBB);
    }

    // Short destination panics.
    so_byte small512[sha512_size - 1];
    so_bytes short512 = so_make_slice(so_bytes, small512);
    testing_want_panic(t, sha512_sum512(short512, (so_bytes){0}));

    sha512_digest d512 = sha512_new();
    testing_want_panic(t, sha512_digest_sum(&d512, short512));

    so_byte small384[sha512_size384 - 1];
    so_bytes short384 = so_make_slice(so_bytes, small384);
    testing_want_panic(t, sha512_sum384(short384, (so_bytes){0}));

    sha512_digest d384 = sha512_new384();
    testing_want_panic(t, sha512_digest_sum(&d384, short384));
}

static const testing_test tests[] = {
    {"sum", test_sum},
    {"streaming", test_streaming},
    {"sum_non_destructive", test_sum_non_destructive},
    {"reset_and_copy", test_reset_and_copy},
    {"writer", test_writer},
    {"algo", test_algo},
    {"large", test_large},
    {"dst_bounds", test_dst_bounds},
};

const testing_suite sha512_tests = {"sha512", tests, so_countof(tests)};
