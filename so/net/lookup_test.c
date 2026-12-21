#if __STDC_HOSTED__

#include "so/net/net.h"
#include "so/strconv/strconv.h"
#include "so/testing/testing.h"

// The tests use only literals and localhost, which /etc/hosts or the
// system resolves without a network.

static netip_addr addr(const char* s) {
    return netip_must_parse_addr(so_make_string(s));
}

static void test_lookup_literal(testing_t* t) {
    static const char* lits[] = {"192.0.2.1", "2001:db8::68", "::ffff:192.0.2.1", "::"};
    for (size_t i = 0; i < so_countof(lits); i++) {
        testing_row(t, (so_int)i);
        netip_addr ips[2];
        so_int n = -1;
        testing_want_equal(t, net_lookup_host(so_make_slice(netip_addrs, ips), so_make_string(lits[i]), &n), NULL);
        testing_want_equal(t, n, 1);
        // An IPv4-mapped literal stays IPv6.
        testing_want_true(t, netip_addr_equal(ips[0], addr(lits[i])));
    }
}

static void test_lookup_localhost(testing_t* t) {
    netip_addr ips[8];
    so_int n = -1;
    if (!testing_want_equal(t, net_lookup_host(so_make_slice(netip_addrs, ips), so_str("localhost"), &n), NULL)) return;
    testing_want_true(t, n >= 1);
    for (so_int i = 0; i < n; i++) {
        testing_want_true(t, netip_addr_is_loopback(ips[i]));
        for (so_int j = 0; j < i; j++) testing_want_true(t, !netip_addr_equal(ips[i], ips[j]));
    }
    // A shorter slice gets fewer addresses, and n may be NULL.
    netip_addr one[1];
    testing_want_equal(t, net_lookup_host(so_make_slice(netip_addrs, one), so_str("localhost"), NULL), NULL);
    testing_want_true(t, netip_addr_equal(one[0], ips[0]));
}

static void test_lookup_fail(testing_t* t) {
    netip_addr ips[2];
    netip_addrs addrs = so_make_slice(netip_addrs, ips);
    so_int n = -1;
    testing_want_equal(t, net_lookup_host(addrs, so_str(""), &n), &net_err_no_such_host);
    testing_want_equal(t, n, 0);
    testing_want_equal(t, net_lookup_host(addrs, so_str("fe80::1%eth0"), NULL), &net_err_no_such_host);
    testing_want_equal(t, net_lookup_host(addrs, so_str("local\0host"), NULL), &net_err_no_such_host);
    testing_want_equal(t, net_lookup_host((netip_addrs){0}, so_str("localhost"), NULL), &net_err_invalid);

    // The .invalid domain never resolves; without DNS the lookup fails
    // with net_err_io instead.
    so_error* err = net_lookup_host(addrs, so_str("nonexistent.invalid"), &n);
    testing_want_true(t, err == &net_err_no_such_host || err == &net_err_io);
    testing_want_equal(t, n, 0);
}

static void test_lookup_port(testing_t* t) {
    static const struct {
        const char* service;
        uint16_t port;
        so_error* err;
    } tests[] = {
        {"80", 80, NULL},
        {"0", 0, NULL},
        {"", 0, NULL},
        {"65535", 65535, NULL},
        {"00080", 80, NULL},
        {"http", 80, NULL},
        {"https", 443, NULL},
        {"65536", 0, &net_err_invalid_port},
        {"99999999999", 0, &net_err_invalid_port},
        {"-1", 0, &net_err_invalid_port},
        {"80a", 0, &net_err_invalid_port},
        {"nosuchservice", 0, &net_err_invalid_port},
    };
    for (size_t i = 0; i < so_countof(tests); i++) {
        testing_row(t, (so_int)i);
        uint16_t port = 1;
        testing_want_equal(t, net_lookup_port(so_make_string(tests[i].service), &port), tests[i].err);
        testing_want_equal(t, port, tests[i].port);
    }
}

static void test_resolve_addr_port(testing_t* t) {
    static const struct {
        const char* address;
        const char* want;
        so_error* err;
    } tests[] = {
        {"192.0.2.1:80", "192.0.2.1:80", NULL},
        {"[2001:db8::1]:http", "[2001:db8::1]:80", NULL},
        {":8080", "0.0.0.0:8080", NULL},
        {":", "0.0.0.0:0", NULL},
        {"192.0.2.1", NULL, &net_err_missing_port},
        {"::1:80", NULL, &net_err_too_many_colons},
        {"192.0.2.1:70000", NULL, &net_err_invalid_port},
        {"[fe80::1%eth0]:80", NULL, &net_err_no_such_host},
    };
    for (size_t i = 0; i < so_countof(tests); i++) {
        testing_row(t, (so_int)i);
        netip_addr_port ap;
        testing_want_equal(t, net_resolve_addr_port(so_make_string(tests[i].address), &ap), tests[i].err);
        netip_addr_port want = {0};
        if (tests[i].want != NULL) want = netip_must_parse_addr_port(so_make_string(tests[i].want));
        testing_want_true(t, netip_addr_port_equal(ap, want));
    }

    netip_addr_port ap;
    if (testing_want_equal(t, net_resolve_addr_port(so_str("localhost:53"), &ap), NULL)) {
        testing_want_true(t, netip_addr_is_loopback(ap.addr));
        testing_want_equal(t, ap.port, 53);
    }
}

static void test_dial_tcp_host(testing_t* t) {
#ifdef _WIN32
    testing_skip(t, "flaky");
    return;
#endif
    // The listener is IPv4 only. If localhost resolves to ::1 first, the
    // dial is refused there and falls back to 127.0.0.1.
    net_tcp_listener l;
    netip_addr_port laddr = {addr("127.0.0.1"), 0};
    if (!testing_want_equal(t, net_listen_tcp(laddr, &l), NULL)) return;
    uint16_t port = net_tcp_listener_addr(&l).port;
    so_byte pbuf[8], buf[32];
    so_string sport = strconv_itoa(so_make_slice(so_bytes, pbuf), port);
    so_string address = net_join_host_port(so_make_slice(so_bytes, buf), so_str("localhost"), sport);

    net_tcp_conn client, server;
    if (testing_want_equal(t, net_dial_tcp_host(address, time_second, &client), NULL)) {
        testing_want_equal(t, net_tcp_listener_accept(&l, &server), NULL);
        testing_want_true(t, netip_addr_port_equal(net_tcp_conn_remote_addr(&client), net_tcp_listener_addr(&l)));
        net_tcp_conn_close(&server);
        net_tcp_conn_close(&client);
    }
    net_tcp_listener_close(&l);

    // With nothing listening, the first error is reported.
    testing_want_equal(t, net_dial_tcp_host(address, 0, &client), &net_err_conn_refused);
    testing_want_true(t, !client.open);
    testing_want_equal(t, net_dial_tcp_host(so_str("localhost"), 0, &client), &net_err_missing_port);
    testing_want_equal(t, net_dial_tcp_host(so_str(":80"), 0, &client), &net_err_no_such_host);
}

static const testing_test tests[] = {
    {"lookup_literal", test_lookup_literal},
    {"lookup_localhost", test_lookup_localhost},
    {"lookup_fail", test_lookup_fail},
    {"lookup_port", test_lookup_port},
    {"resolve_addr_port", test_resolve_addr_port},
    {"dial_tcp_host", test_dial_tcp_host},
};

const testing_suite net_lookup_tests = {"net_lookup", tests, so_countof(tests)};

#endif  // __STDC_HOSTED__
