#include "so/hash/hash.h"
#include "so/testing/testing.h"

static void dummy_init(hash_state* s) {
    (void)s;
}

static void dummy_write(hash_state* s, so_bytes p) {
    (void)s;
    (void)p;
}

static so_bytes dummy_sum(const hash_state* s, so_bytes dst) {
    (void)s;
    return dst;
}

static void test_state_layout(testing_t* t) {
    testing_want_equal(t, (so_int)sizeof(hash_state), hash_max_state);
    testing_want_true(t, _Alignof(hash_state) >= 8);
}

static void test_algo_check(testing_t* t) {
    hash_algo valid = {
        .init = dummy_init,
        .write = dummy_write,
        .sum = dummy_sum,
        .state_size = 64,
        .size = 32,
        .block_size = 64,
    };
    hash_algo_check(&valid);

    testing_want_panic(t, hash_algo_check(NULL));

    hash_algo bad = valid;
    bad.init = NULL;
    testing_want_panic(t, hash_algo_check(&bad));

    bad = valid;
    bad.write = NULL;
    testing_want_panic(t, hash_algo_check(&bad));

    bad = valid;
    bad.sum = NULL;
    testing_want_panic(t, hash_algo_check(&bad));

    bad = valid;
    bad.state_size = 0;
    testing_want_panic(t, hash_algo_check(&bad));

    bad = valid;
    bad.state_size = hash_max_state + 1;
    testing_want_panic(t, hash_algo_check(&bad));

    bad = valid;
    bad.size = 0;
    testing_want_panic(t, hash_algo_check(&bad));

    bad = valid;
    bad.size = hash_max_size + 1;
    testing_want_panic(t, hash_algo_check(&bad));

    bad = valid;
    bad.block_size = 0;
    testing_want_panic(t, hash_algo_check(&bad));

    bad = valid;
    bad.block_size = hash_max_block + 1;
    testing_want_panic(t, hash_algo_check(&bad));
}

static const testing_test tests[] = {
    {"state_layout", test_state_layout},
    {"algo_check", test_algo_check},
};

const testing_suite hash_tests = {"hash", tests, so_countof(tests)};
