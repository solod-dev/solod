#include "so/testing/testing.h"
#include "so/uuid/uuid.h"

static void example_new_v4(testing_t* t) {
    // Generate a random v4 UUID and format it into a stack buffer.
    uuid_uuid u = uuid_new_v4();
    so_byte buf[uuid_len];
    so_string s = uuid_string(u, so_make_slice(so_bytes, buf));

    testing_want_equal(t, s.len, uuid_len);
    testing_want_equal(t, uuid_version(u), 4);
}

static void example_new_v7(testing_t* t) {
    // Generate a time-ordered v7 UUID and inspect its timestamp.
    time_time ts = time_unix_milli(1645557742000LL);
    uuid_uuid u = uuid_new_v7_at(ts);

    testing_want_equal(t, uuid_version(u), 7);
    testing_want_true(t, time_time_equal(uuid_time(u), ts));
}

static void example_parse(testing_t* t) {
    // uuid_parse accepts canonical, braced, URN, and 32-char hex forms.
    uuid_uuid a, b;
    testing_want_equal(t, uuid_parse(so_str("f81d4fae-7dec-11d0-a765-00a0c91e6bf6"), &a), NULL);
    testing_want_equal(t, uuid_parse(so_str("urn:uuid:F81D4FAE-7DEC-11D0-A765-00A0C91E6BF6"), &b),
                       NULL);
    testing_want_true(t, uuid_equal(a, b));
}

static const testing_test tests[] = {
    {"new_v4", example_new_v4},
    {"new_v7", example_new_v7},
    {"parse", example_parse},
};

const testing_suite uuid_examples = {"uuid_examples", tests, so_countof(tests)};
