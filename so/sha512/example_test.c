#include "so/hex/hex.h"
#include "so/sha512/sha512.h"
#include "so/strings/strings.h"
#include "so/testing/testing.h"

static void example_sum512(testing_t* t) {
    so_byte buf[sha512_size];
    so_bytes sum = sha512_sum512(so_make_slice(so_bytes, buf), so_string_bytes(so_str("hello world\n")));

    so_byte hex_buf[sha512_size * 2];
    so_bytes hex_dst = so_make_slice(so_bytes, hex_buf);
    so_int n = hex_encode(hex_dst, sum);
    testing_want_equal(t, so_bytes_string(so_slice(hex_dst, 0, n)),
                       so_str("db3974a97f2407b7cae1ae637c0030687a11913274d578492558e39c16c017de"
                              "84eacdc8c62fe34ee4e12b4b1428817f09b6a2760c3f8a664ceae94d2434a593"));
}

static void example_sum384(testing_t* t) {
    so_byte buf[sha512_size384];
    so_bytes sum = sha512_sum384(so_make_slice(so_bytes, buf), so_string_bytes(so_str("hello world\n")));

    so_byte hex_buf[sha512_size384 * 2];
    so_bytes hex_dst = so_make_slice(so_bytes, hex_buf);
    so_int n = hex_encode(hex_dst, sum);
    testing_want_equal(t, so_bytes_string(so_slice(hex_dst, 0, n)),
                       so_str("6b3b69ff0a404f28d75e98a066d3fc64fffd9940870cc68b"
                              "ece28545b9a75086b343d7a1366838083e4b8f3ca6fd3c80"));
}

static void example_digest(testing_t* t) {
    sha512_digest d = sha512_new();
    strings_reader r = strings_new_reader(so_str("hello world\n"));
    so_error* err = io_copy(sha512_digest_as_writer(&d), strings_reader_as_reader(&r), NULL);
    testing_want_equal(t, err, NULL);

    so_byte buf[sha512_size];
    so_bytes sum = sha512_digest_sum(&d, so_make_slice(so_bytes, buf));

    so_byte hex_buf[sha512_size * 2];
    so_bytes hex_dst = so_make_slice(so_bytes, hex_buf);
    so_int n = hex_encode(hex_dst, sum);
    testing_want_equal(t, so_bytes_string(so_slice(hex_dst, 0, n)),
                       so_str("db3974a97f2407b7cae1ae637c0030687a11913274d578492558e39c16c017de"
                              "84eacdc8c62fe34ee4e12b4b1428817f09b6a2760c3f8a664ceae94d2434a593"));
}

static so_bytes sum_with_algo(const hash_algo* algo, so_bytes dst, so_bytes data) {
    hash_algo_check(algo);
    hash_state s;
    algo->init(&s);
    algo->write(&s, data);
    return algo->sum(&s, dst);
}

static void example_algo(testing_t* t) {
    so_byte buf[hash_max_size];
    so_bytes sum = sum_with_algo(&sha512_algo384, so_make_slice(so_bytes, buf), so_string_bytes(so_str("hello world\n")));
    testing_want_equal(t, sum.len, sha512_size384);

    so_byte hex_buf[sha512_size384 * 2];
    so_bytes hex_dst = so_make_slice(so_bytes, hex_buf);
    so_int n = hex_encode(hex_dst, sum);
    testing_want_equal(t, so_bytes_string(so_slice(hex_dst, 0, n)),
                       so_str("6b3b69ff0a404f28d75e98a066d3fc64fffd9940870cc68b"
                              "ece28545b9a75086b343d7a1366838083e4b8f3ca6fd3c80"));
}

static const testing_test tests[] = {
    {"sum512", example_sum512},
    {"sum384", example_sum384},
    {"digest", example_digest},
    {"algo", example_algo},
};

const testing_suite sha512_examples = {"sha512_examples", tests, so_countof(tests)};
