#include "so/hex/hex.h"
#include "so/sha256/sha256.h"
#include "so/strings/strings.h"
#include "so/testing/testing.h"

static void example_sum256(testing_t* t) {
    so_byte buf[sha256_size];
    so_bytes sum = sha256_sum256(so_make_slice(so_bytes, buf), so_string_bytes(so_str("hello world\n")));

    so_byte hex_buf[sha256_size * 2];
    so_bytes hex_dst = so_make_slice(so_bytes, hex_buf);
    so_int n = hex_encode(hex_dst, sum);
    testing_want_equal(t, so_bytes_string(so_slice(hex_dst, 0, n)),
                       so_str("a948904f2f0f479b8f8197694b30184b0d2ed1c1cd2a1ec0fb85d299a192a447"));
}

static void example_digest(testing_t* t) {
    sha256_digest d = sha256_new();
    strings_reader r = strings_new_reader(so_str("hello world\n"));
    so_error* err = io_copy(sha256_digest_as_writer(&d), strings_reader_as_reader(&r), NULL);
    testing_want_equal(t, err, NULL);

    so_byte buf[sha256_size];
    so_bytes sum = sha256_digest_sum(&d, so_make_slice(so_bytes, buf));

    so_byte hex_buf[sha256_size * 2];
    so_bytes hex_dst = so_make_slice(so_bytes, hex_buf);
    so_int n = hex_encode(hex_dst, sum);
    testing_want_equal(t, so_bytes_string(so_slice(hex_dst, 0, n)),
                       so_str("a948904f2f0f479b8f8197694b30184b0d2ed1c1cd2a1ec0fb85d299a192a447"));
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
    so_bytes sum = sum_with_algo(&sha256_algo, so_make_slice(so_bytes, buf), so_string_bytes(so_str("hello world\n")));
    testing_want_equal(t, sum.len, sha256_size);

    so_byte hex_buf[sha256_size * 2];
    so_bytes hex_dst = so_make_slice(so_bytes, hex_buf);
    so_int n = hex_encode(hex_dst, sum);
    testing_want_equal(t, so_bytes_string(so_slice(hex_dst, 0, n)),
                       so_str("a948904f2f0f479b8f8197694b30184b0d2ed1c1cd2a1ec0fb85d299a192a447"));
}

static const testing_test tests[] = {
    {"sum256", example_sum256},
    {"digest", example_digest},
    {"algo", example_algo},
};

const testing_suite sha256_examples = {"sha256_examples", tests, so_countof(tests)};
