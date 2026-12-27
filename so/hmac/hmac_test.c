#include "so/hex/hex.h"
#include "so/hmac/hmac.h"
#include "so/sha256/sha256.h"
#include "so/sha512/sha512.h"
#include "so/strings/strings.h"
#include "so/testing/testing.h"

typedef struct mac_case {
    so_string key;
    so_string msg;
    so_string want256;
    so_string want384;
    so_string want512;
} mac_case;

static const mac_case mac_cases[] = {
#include "so/hmac/testdata/mac.inc"
};

static so_string hex_tag(so_bytes tag, so_byte out[hash_max_size * 2]) {
    so_bytes dst = {out, hash_max_size * 2, hash_max_size * 2};
    so_int n = hex_encode(dst, tag);
    return so_bytes_string(so_slice(dst, 0, n));
}

static void check_algo(testing_t* t, const hash_algo* algo, so_bytes key, so_bytes msg, so_string want) {
    hmac_mac h = hmac_new(algo, key);
    testing_want_equal(t, hmac_mac_size(&h), algo->size);
    testing_want_equal(t, hmac_mac_block_size(&h), algo->block_size);

    hmac_mac_write(&h, msg);
    so_byte buf[hash_max_size];
    so_byte hex_buf[hash_max_size * 2];
    so_bytes tag = hmac_mac_sum(&h, so_make_slice(so_bytes, buf));
    testing_want_equal(t, tag.len, algo->size);
    testing_want_equal(t, hex_tag(tag, hex_buf), want);
}

static void test_vectors(testing_t* t) {
    for (so_int i = 0; i < so_countof(mac_cases); i++) {
        testing_row(t, i);
        so_bytes key = so_string_bytes(mac_cases[i].key);
        so_bytes msg = so_string_bytes(mac_cases[i].msg);
        check_algo(t, &sha256_algo, key, msg, mac_cases[i].want256);
        check_algo(t, &sha512_algo384, key, msg, mac_cases[i].want384);
        check_algo(t, &sha512_algo, key, msg, mac_cases[i].want512);
    }
}

static void test_streaming(testing_t* t) {
    static const so_int chunks[] = {1, 7, 31, 64, 128};
    so_byte buf[hash_max_size];
    so_byte hex_buf[hash_max_size * 2];
    so_bytes dst = so_make_slice(so_bytes, buf);

    for (so_int i = 0; i < so_countof(mac_cases); i++) {
        testing_row(t, i);
        so_bytes key = so_string_bytes(mac_cases[i].key);
        so_bytes msg = so_string_bytes(mac_cases[i].msg);
        for (so_int c = 0; c < so_countof(chunks); c++) {
            so_int step = chunks[c];
            hmac_mac h256 = hmac_new(&sha256_algo, key);
            hmac_mac h512 = hmac_new(&sha512_algo, key);
            for (so_int off = 0; off < msg.len; off += step) {
                so_int end = off + step < msg.len ? off + step : msg.len;
                so_bytes p = so_slice(msg, off, end);
                hmac_mac_write(&h256, p);
                hmac_mac_write(&h512, p);
            }
            testing_want_equal(t, hex_tag(hmac_mac_sum(&h256, dst), hex_buf), mac_cases[i].want256);
            testing_want_equal(t, hex_tag(hmac_mac_sum(&h512, dst), hex_buf), mac_cases[i].want512);
        }
    }
}

static void test_sum_non_destructive(testing_t* t) {
    so_byte b1[sha256_size], b2[sha256_size], b3[sha256_size], want_buf[sha256_size];
    so_bytes key = so_string_bytes(so_str("Jefe"));

    hmac_mac h = hmac_new(&sha256_algo, key);
    hmac_mac_write(&h, so_string_bytes(so_str("what do ya want ")));
    so_bytes s1 = hmac_mac_sum(&h, so_make_slice(so_bytes, b1));
    so_bytes s2 = hmac_mac_sum(&h, so_make_slice(so_bytes, b2));
    testing_want_true(t, hmac_equal(s1, s2));

    // Writing more after sum continues cleanly.
    hmac_mac_write(&h, so_string_bytes(so_str("for nothing?")));
    so_bytes s3 = hmac_mac_sum(&h, so_make_slice(so_bytes, b3));

    hmac_mac ref = hmac_new(&sha256_algo, key);
    hmac_mac_write(&ref, so_string_bytes(so_str("what do ya want for nothing?")));
    so_bytes want = hmac_mac_sum(&ref, so_make_slice(so_bytes, want_buf));
    testing_want_true(t, hmac_equal(s3, want));
}

static void test_reset_and_copy(testing_t* t) {
    so_byte b1[hash_max_size], b2[hash_max_size];
    so_byte h1[hash_max_size * 2], h2[hash_max_size * 2];
    so_bytes d1 = so_make_slice(so_bytes, b1);
    so_bytes d2 = so_make_slice(so_bytes, b2);

    // Copying an hmac_mac clones its state independently.
    so_bytes key = so_string_bytes(so_str("secret"));
    hmac_mac a = hmac_new(&sha256_algo, key);
    hmac_mac_write(&a, so_string_bytes(so_str("hello ")));
    hmac_mac b = a;
    hmac_mac_write(&a, so_string_bytes(so_str("world")));
    hmac_mac_write(&b, so_string_bytes(so_str("solod")));

    hmac_mac ref_a = hmac_new(&sha256_algo, key);
    hmac_mac_write(&ref_a, so_string_bytes(so_str("hello world")));
    hmac_mac ref_b = hmac_new(&sha256_algo, key);
    hmac_mac_write(&ref_b, so_string_bytes(so_str("hello solod")));
    testing_want_true(t, hmac_equal(hmac_mac_sum(&a, d1), hmac_mac_sum(&ref_a, d2)));
    testing_want_true(t, hmac_equal(hmac_mac_sum(&b, d1), hmac_mac_sum(&ref_b, d2)));

    // Resetting reuses the key (including >block-size keys) across messages.
    so_bytes long_key = so_string_bytes(mac_cases[4].key);
    hmac_mac reused = hmac_new(&sha256_algo, long_key);
    hmac_mac_write(&reused, so_string_bytes(mac_cases[4].msg));
    testing_want_equal(t, hex_tag(hmac_mac_sum(&reused, d1), h1), mac_cases[4].want256);

    hmac_mac_reset(&reused);
    hmac_mac_write(&reused, so_string_bytes(mac_cases[5].msg));
    testing_want_equal(t, hex_tag(hmac_mac_sum(&reused, d1), h1), mac_cases[5].want256);

    // Resetting again produces the first result again.
    hmac_mac_reset(&reused);
    hmac_mac_write(&reused, so_string_bytes(mac_cases[4].msg));
    testing_want_equal(t, hex_tag(hmac_mac_sum(&reused, d2), h2), mac_cases[4].want256);

    // Zero-initialized hmac_mac panics on use.
    hmac_mac z = {0};
    testing_want_panic(t, hmac_mac_reset(&z));
    testing_want_panic(t, hmac_mac_write(&z, (so_bytes){0}));
    testing_want_panic(t, hmac_mac_sum(&z, d1));
    testing_want_panic(t, hmac_mac_size(&z));
    testing_want_panic(t, hmac_mac_block_size(&z));
}

static void test_writer(testing_t* t) {
    hmac_mac h = hmac_new(&sha256_algo, so_string_bytes(so_str("Jefe")));
    strings_reader r = strings_new_reader(so_str("what do ya want for nothing?"));
    int64_t n = 0;
    so_error* err = io_copy(hmac_mac_as_writer(&h), strings_reader_as_reader(&r), &n);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, n, 28);

    so_byte buf[sha256_size];
    so_byte hex_buf[hash_max_size * 2];
    so_bytes tag = hmac_mac_sum(&h, so_make_slice(so_bytes, buf));
    testing_want_equal(t, hex_tag(tag, hex_buf),
                       so_str("5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"));
}

static void test_equal(testing_t* t) {
    // Empty / NULL slices are equal.
    testing_want_true(t, hmac_equal((so_bytes){0}, (so_bytes){0}));

    so_byte a[32], b[32];
    for (so_int i = 0; i < so_countof(a); i++) {
        a[i] = (so_byte)(i * 7 + 1);
        b[i] = a[i];
    }
    so_bytes sa = so_make_slice(so_bytes, a);
    so_bytes sb = so_make_slice(so_bytes, b);
    testing_want_true(t, hmac_equal(sa, sb));

    // Different lengths are not equal.
    testing_want_true(t, !hmac_equal(sa, so_slice(sb, 0, 31)));
    testing_want_true(t, !hmac_equal(so_slice(sa, 0, 0), sb));

    // Single-bit differences at start, middle, and end.
    for (so_int i = 0; i < so_countof(a); i++) {
        b[i] ^= 1;
        testing_want_true(t, !hmac_equal(sa, sb));
        b[i] ^= 1;
    }
    testing_want_true(t, hmac_equal(sa, sb));
}

static void test_dst_bounds(testing_t* t) {
    // NULL algo panics.
    testing_want_panic(t, hmac_new(NULL, (so_bytes){0}));

    // Empty / NULL key and message are valid, and trailing dst bytes stay untouched.
    hmac_mac h = hmac_new(&sha256_algo, (so_bytes){0});
    hmac_mac_write(&h, (so_bytes){0});
    so_byte buf[sha256_size + 4];
    for (so_int i = 0; i < so_countof(buf); i++) buf[i] = 0xAA;
    so_bytes tag = hmac_mac_sum(&h, so_make_slice(so_bytes, buf));
    testing_want_equal(t, tag.len, sha256_size);
    for (so_int i = sha256_size; i < so_countof(buf); i++) {
        testing_want_equal(t, buf[i], (so_byte)0xAA);
    }

    // Short destination panics.
    so_byte small[sha256_size - 1];
    testing_want_panic(t, hmac_mac_sum(&h, so_make_slice(so_bytes, small)));
}

static const testing_test tests[] = {
    {"vectors", test_vectors},
    {"streaming", test_streaming},
    {"sum_non_destructive", test_sum_non_destructive},
    {"reset_and_copy", test_reset_and_copy},
    {"writer", test_writer},
    {"equal", test_equal},
    {"dst_bounds", test_dst_bounds},
};

const testing_suite hmac_tests = {"hmac", tests, so_countof(tests)};
