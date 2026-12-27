#include "so/hex/hex.h"
#include "so/hmac/hmac.h"
#include "so/sha256/sha256.h"
#include "so/sha512/sha512.h"
#include "so/strings/strings.h"
#include "so/testing/testing.h"

static void example_sha256(testing_t* t) {
    hmac_mac h = hmac_new(&sha256_algo, so_string_bytes(so_str("secret")));
    hmac_mac_write(&h, so_string_bytes(so_str("hello world\n")));

    so_byte buf[sha256_size];
    so_bytes tag = hmac_mac_sum(&h, so_make_slice(so_bytes, buf));

    so_byte hex_buf[sha256_size * 2];
    so_bytes hex_dst = so_make_slice(so_bytes, hex_buf);
    so_int n = hex_encode(hex_dst, tag);
    testing_want_equal(t, so_bytes_string(so_slice(hex_dst, 0, n)),
                       so_str("6dc8750717249a7f056dc06f26ff617ae5a7cf18980d4f179657eb93617a553a"));
}

static void example_sha512(testing_t* t) {
    hmac_mac h = hmac_new(&sha512_algo, so_string_bytes(so_str("secret")));
    hmac_mac_write(&h, so_string_bytes(so_str("hello world\n")));

    so_byte buf[sha512_size];
    so_bytes tag = hmac_mac_sum(&h, so_make_slice(so_bytes, buf));

    so_byte hex_buf[sha512_size * 2];
    so_bytes hex_dst = so_make_slice(so_bytes, hex_buf);
    so_int n = hex_encode(hex_dst, tag);
    testing_want_equal(t, so_bytes_string(so_slice(hex_dst, 0, n)),
                       so_str("904debc0ded12d4414c2f0289ee1da4a50287e18785593ce97a9cf5788c4eee0"
                              "72afb6ae532f86ea41aef9be4593347e5adec8dc5cac2834a40d7bcfcd778335"));
}

static bool valid_mac(so_bytes message, so_bytes message_mac, so_bytes key) {
    hmac_mac h = hmac_new(&sha256_algo, key);
    hmac_mac_write(&h, message);
    so_byte expected[sha256_size];
    so_bytes tag = hmac_mac_sum(&h, so_make_slice(so_bytes, expected));
    return hmac_equal(message_mac, tag);
}

static void example_verify(testing_t* t) {
    so_bytes key = so_string_bytes(so_str("secret"));
    so_bytes msg = so_string_bytes(so_str("hello world\n"));

    so_byte received[sha256_size];
    so_int n = 0;
    so_error* err = hex_decode(so_make_slice(so_bytes, received),
                               so_string_bytes(so_str("6dc8750717249a7f056dc06f26ff617ae5a7cf18980d4f179657eb93617a553a")),
                               &n);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, n, sha256_size);

    testing_want_true(t, valid_mac(msg, so_make_slice(so_bytes, received), key));
    received[0] ^= 1;
    testing_want_true(t, !valid_mac(msg, so_make_slice(so_bytes, received), key));
}

static void example_writer(testing_t* t) {
    hmac_mac h = hmac_new(&sha256_algo, so_string_bytes(so_str("secret")));
    strings_reader r = strings_new_reader(so_str("hello world\n"));
    so_error* err = io_copy(hmac_mac_as_writer(&h), strings_reader_as_reader(&r), NULL);
    testing_want_equal(t, err, NULL);

    so_byte buf[sha256_size];
    so_bytes tag = hmac_mac_sum(&h, so_make_slice(so_bytes, buf));

    so_byte hex_buf[sha256_size * 2];
    so_bytes hex_dst = so_make_slice(so_bytes, hex_buf);
    so_int n = hex_encode(hex_dst, tag);
    testing_want_equal(t, so_bytes_string(so_slice(hex_dst, 0, n)),
                       so_str("6dc8750717249a7f056dc06f26ff617ae5a7cf18980d4f179657eb93617a553a"));
}

static const testing_test tests[] = {
    {"sha256", example_sha256},
    {"sha512", example_sha512},
    {"verify", example_verify},
    {"writer", example_writer},
};

const testing_suite hmac_examples = {"hmac_examples", tests, so_countof(tests)};
