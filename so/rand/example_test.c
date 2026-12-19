#include "so/rand/rand.h"
#include "so/testing/testing.h"

static void example_global(testing_t* t) {
    // The global generator needs no setup:
    // each thread seeds its own on first use.
    so_int die = rand_rand_intn(rand_global(), 6) + 1;
    testing_want_true(t, die >= 1 && die <= 6);

    // Keep the pointer for more than one call.
    rand_rand* r = rand_global();
    double f = rand_rand_float64(r);
    testing_want_true(t, f >= 0.0 && f < 1.0);
}

static void example_rand(testing_t* t) {
    // A seeded generator gives the same sequence on every run and target.
    rand_pcg p = rand_new_pcg(1, 2);
    rand_rand r = rand_new(rand_pcg_as_source(&p));
    testing_want_equal(t, rand_rand_uint64(&r), UINT64_C(0xc4f5a58656eef510));
    testing_want_equal(t, rand_rand_intn(&r, 100), 61);
    testing_want_equal(t, rand_rand_uint32n(&r, 10), 7);
}

static void example_pcg_save(testing_t* t) {
    rand_pcg p = rand_new_pcg(1, 2);
    rand_pcg_uint64(&p);

    // Save the state into a fixed-size buffer.
    so_byte buf[rand_pcg_binary_len];
    so_bytes state = rand_pcg_append_binary(&p, (so_bytes){buf, 0, so_countof(buf)});
    uint64_t next = rand_pcg_uint64(&p);

    // Restore it into another generator, which continues the sequence.
    rand_pcg q = {0};
    so_error* err = rand_pcg_unmarshal_binary(&q, state);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, rand_pcg_uint64(&q), next);
}

static const testing_test tests[] = {
    {"global", example_global},
    {"rand", example_rand},
    {"pcg_save", example_pcg_save},
};

const testing_suite rand_examples = {"rand_examples", tests, so_countof(tests)};
