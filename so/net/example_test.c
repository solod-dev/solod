#include "so/net/net.h"
#include "so/testing/testing.h"

static void example_split_host_port(testing_t* t) {
    so_string host, port;
    so_error* err = net_split_host_port(so_str("[2001:db8::1]:443"), &host, &port);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, host, so_str("2001:db8::1"));
    testing_want_equal(t, port, so_str("443"));

    // An IPv6 address needs brackets.
    err = net_split_host_port(so_str("2001:db8::1:443"), &host, &port);
    testing_want_equal(t, err, &net_err_too_many_colons);
}

static void example_join_host_port(testing_t* t) {
    so_byte buf[64];
    so_string s = net_join_host_port(so_make_slice(so_bytes, buf), so_str("::1"), so_str("8080"));
    testing_want_equal(t, s, so_str("[::1]:8080"));
    s = net_join_host_port(so_make_slice(so_bytes, buf), so_str("localhost"), so_str("http"));
    testing_want_equal(t, s, so_str("localhost:http"));
}

static const testing_test tests[] = {
    {"split_host_port", example_split_host_port},
    {"join_host_port", example_join_host_port},
};

const testing_suite net_examples = {"net_examples", tests, so_countof(tests)};
