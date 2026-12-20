#if __STDC_HOSTED__

#include "so/net/net.h"
#include "so/testing/testing.h"

// Test vectors come from Go's net (see gen/net).

typedef struct {
    so_string hostport;
    so_error* err;
    so_string host, port;
} split_case;
static const split_case split_cases[] = {
#include "so/net/testdata/split.inc"
};

typedef struct {
    so_string host, port, want;
} join_case;
static const join_case join_cases[] = {
#include "so/net/testdata/join.inc"
};

static void test_split_host_port(testing_t* t) {
    for (so_int i = 0; i < so_countof(split_cases); i++) {
        testing_row(t, i);
        const split_case* c = &split_cases[i];
        so_string host, port;
        so_error* err = net_split_host_port(c->hostport, &host, &port);
        testing_want_equal(t, err, c->err);
        testing_want_equal(t, host, c->host);
        testing_want_equal(t, port, c->port);
        if (err) continue;
        // The results are views into hostport.
        testing_want_true(t, host.data >= c->hostport.data && host.data + host.len <= c->hostport.data + c->hostport.len);
        testing_want_true(t, port.data + port.len == c->hostport.data + c->hostport.len);
    }
}

static void test_join_host_port(testing_t* t) {
    so_byte buf[64];
    for (so_int i = 0; i < so_countof(join_cases); i++) {
        testing_row(t, i);
        const join_case* c = &join_cases[i];
        // The documented bound is enough.
        so_int n = c->host.len + c->port.len + 3;
        so_string got = net_join_host_port((so_bytes){buf, 0, n}, c->host, c->port);
        testing_want_equal(t, got, c->want);
        testing_want_true(t, got.data == buf);
    }
}

static void test_join_too_small(testing_t* t) {
    so_byte buf[8];
    testing_want_panic(t, net_join_host_port((so_bytes){buf, 0, 6}, so_str("::1"), so_str("80")));
    testing_want_equal(t, net_join_host_port((so_bytes){buf, 0, 8}, so_str("::1"), so_str("80")), so_str("[::1]:80"));
}

static void test_split_join(testing_t* t) {
    // Joining split parts gives back the address, brackets included.
    so_string addrs[] = {so_str("example.com:443"), so_str("[::1]:80"), so_str("[fe80::1%lo0]:http"), so_str(":0")};
    so_byte buf[64];
    for (so_int i = 0; i < so_countof(addrs); i++) {
        testing_row(t, i);
        so_string host, port;
        testing_want_equal(t, net_split_host_port(addrs[i], &host, &port), NULL);
        testing_want_equal(t, net_join_host_port(so_make_slice(so_bytes, buf), host, port), addrs[i]);
    }
}

static const testing_test tests[] = {
    {"split_host_port", test_split_host_port},
    {"join_host_port", test_join_host_port},
    {"join_too_small", test_join_too_small},
    {"split_join", test_split_join},
};

const testing_suite net_tests = {"net", tests, so_countof(tests)};

#endif  // __STDC_HOSTED__
