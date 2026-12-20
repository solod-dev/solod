#include "so/netip/netip.h"
#include "so/testing/testing.h"

static void example_parse_addr(testing_t* t) {
    netip_addr ip;
    so_error* err = netip_parse_addr(so_str("2001:0db8:0000:0000:0000:0000:0000:0068"), &ip);
    testing_want_equal(t, err, NULL);

    // Strings use the shortest form.
    so_byte buf[netip_max_addr_len];
    so_string s = netip_addr_string(ip, so_make_slice(so_bytes, buf));
    testing_want_equal(t, s, so_str("2001:db8::68"));
    testing_want_true(t, netip_addr_is6(ip));
    testing_want_true(t, netip_addr_is_global_unicast(ip));

    // Leading zeros are not allowed in IPv4 addresses.
    err = netip_parse_addr(so_str("192.168.01.1"), &ip);
    testing_want_equal(t, err, &netip_err_addr);
}

static void example_unmap(testing_t* t) {
    // An IPv4 address mapped to IPv6 is not equal to the IPv4 address
    // until it's unmapped.
    netip_addr v4 = netip_must_parse_addr(so_str("10.1.2.3"));
    netip_addr v6 = netip_must_parse_addr(so_str("::ffff:10.1.2.3"));
    testing_want_true(t, !netip_addr_equal(v4, v6));
    testing_want_true(t, netip_addr_equal(v4, netip_addr_unmap(v6)));
    testing_want_true(t, netip_addr_is_private(v6));
}

static void example_addr_port(testing_t* t) {
    netip_addr_port p = netip_must_parse_addr_port(so_str("[::1]:8080"));
    testing_want_equal(t, p.port, 8080);
    testing_want_true(t, netip_addr_is_loopback(p.addr));

    // Address-port literal as netip_addr + port.
    netip_addr_port q = {netip_must_parse_addr(so_str("192.0.2.1")), 53};
    so_byte buf[netip_max_addr_port_len];
    testing_want_equal(t, netip_addr_port_string(q, so_make_slice(so_bytes, buf)), so_str("192.0.2.1:53"));
}

static void example_prefix(testing_t* t) {
    netip_prefix p = netip_must_parse_prefix(so_str("10.1.2.3/16"));
    so_byte buf[netip_max_prefix_len];
    so_string s = netip_prefix_string(netip_prefix_masked(p), so_make_slice(so_bytes, buf));
    testing_want_equal(t, s, so_str("10.1.0.0/16"));

    testing_want_true(t, netip_prefix_contains(p, netip_must_parse_addr(so_str("10.1.200.7"))));
    testing_want_true(t, !netip_prefix_contains(p, netip_must_parse_addr(so_str("10.2.0.1"))));
    testing_want_true(t, netip_prefix_overlaps(p, netip_must_parse_prefix(so_str("10.0.0.0/8"))));
}

static const testing_test tests[] = {
    {"parse_addr", example_parse_addr},
    {"unmap", example_unmap},
    {"addr_port", example_addr_port},
    {"prefix", example_prefix},
};

const testing_suite netip_examples = {"netip_examples", tests, so_countof(tests)};
