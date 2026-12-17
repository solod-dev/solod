#include "so/crand/crand.h"
#include "so/testing/testing.h"

static void example_read(testing_t* t) {
    // No error handling is necessary, as crand_read always succeeds
    // (or panics).
    so_byte key[32];
    crand_read(so_make_slice(so_bytes, key));
    testing_want_true(t, true);
}

static void example_text(testing_t* t) {
    so_byte buf[crand_text_len];
    so_string key = crand_text(so_make_slice(so_bytes, buf));
    // The key is base32 and safe to display.
    testing_want_equal(t, key.len, 26);
}

static const testing_test tests[] = {
    {"read", example_read},
    {"text", example_text},
};

const testing_suite crand_examples = {"crand_examples", tests, so_countof(tests)};
