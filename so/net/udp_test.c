#if __STDC_HOSTED__

#include "so/net/net.h"
#include "so/testing/testing.h"

// All tests run in one thread over loopback, where datagrams are neither
// lost nor reordered.

// loopback4 returns 127.0.0.1 with the given port.
static netip_addr_port loopback4(uint16_t port) {
    return (netip_addr_port){netip_must_parse_addr(so_str("127.0.0.1")), port};
}

// bytes returns a view of s for writing.
static so_bytes bytes(so_string s) {
    return (so_bytes){(so_byte*)s.data, s.len, s.len};
}

// soon returns a deadline that keeps a broken test from hanging.
static time_time soon(void) {
    return time_time_add(time_now(), 5 * time_second);
}

// want_read reads a datagram from c and checks that it is want.
static void want_read(testing_t* t, net_udp_conn* c, so_string want) {
    so_byte buf[64];
    so_int n = -1;
    testing_want_equal(t, net_udp_conn_read(c, so_make_slice(so_bytes, buf), &n), NULL);
    testing_want_equal(t, so_bytes_string((so_bytes){buf, n, n}), want);
}

// exchange sends a datagram from the connected client to the unconnected
// server and a reply back.
static void exchange(testing_t* t, net_udp_conn* client, net_udp_conn* server) {
    so_int n = -1;
    testing_want_equal(t, net_udp_conn_write(client, bytes(so_str("ping")), &n), NULL);
    testing_want_equal(t, n, 4);

    so_byte buf[16];
    netip_addr_port from;
    testing_want_equal(t, net_udp_conn_read_from(server, so_make_slice(so_bytes, buf), &n, &from), NULL);
    testing_want_equal(t, so_bytes_string((so_bytes){buf, n, n}), so_str("ping"));
    testing_want_true(t, netip_addr_port_equal(from, net_udp_conn_local_addr(client)));

    testing_want_equal(t, net_udp_conn_write_to(server, bytes(so_str("pong!")), from, &n), NULL);
    testing_want_equal(t, n, 5);
    want_read(t, client, so_str("pong!"));
}

// open_pair listens on laddr and dials the listening socket.
static bool open_pair(testing_t* t, netip_addr_port laddr, net_udp_conn* client, net_udp_conn* server) {
    if (!testing_want_equal(t, net_listen_udp(laddr, server), NULL)) return false;
    if (!testing_want_equal(t, net_dial_udp(net_udp_conn_local_addr(server), client), NULL)) {
        net_udp_conn_close(server);
        return false;
    }
    net_udp_conn_set_deadline(client, soon());
    net_udp_conn_set_deadline(server, soon());
    return true;
}

static void close_pair(testing_t* t, net_udp_conn* client, net_udp_conn* server) {
    testing_want_equal(t, net_udp_conn_close(client), NULL);
    testing_want_equal(t, net_udp_conn_close(server), NULL);
}

static void test_exchange(testing_t* t) {
    net_udp_conn client, server;
    if (!open_pair(t, loopback4(0), &client, &server)) return;
    netip_addr_port saddr = net_udp_conn_local_addr(&server);
    testing_want_true(t, netip_addr_equal(saddr.addr, loopback4(0).addr));
    testing_want_true(t, saddr.port != 0);
    testing_want_true(t, netip_addr_port_equal(net_udp_conn_remote_addr(&client), saddr));
    testing_want_true(t, net_udp_conn_local_addr(&client).port != 0);
    testing_want_true(t, !netip_addr_is_valid(net_udp_conn_remote_addr(&server).addr));
    exchange(t, &client, &server);

    // read_from on a connected socket reports the peer.
    netip_addr_port client_addr = net_udp_conn_local_addr(&client);
    testing_want_equal(t, net_udp_conn_write_to(&server, bytes(so_str("again")), client_addr, NULL), NULL);
    so_byte buf[16];
    netip_addr_port from;
    testing_want_equal(t, net_udp_conn_read_from(&client, so_make_slice(so_bytes, buf), NULL, &from), NULL);
    testing_want_true(t, netip_addr_port_equal(from, saddr));
    close_pair(t, &client, &server);
}

static void test_ipv6(testing_t* t) {
    net_udp_conn client, server;
    netip_addr_port addr = {netip_ipv6_loopback(), 0};
    if (net_listen_udp(addr, &server) != NULL) {
        testing_skip(t, "no IPv6 loopback");
        return;
    }
    net_udp_conn_close(&server);
    if (!open_pair(t, addr, &client, &server)) return;
    testing_want_true(t, netip_addr_is6(net_udp_conn_local_addr(&client).addr));
    exchange(t, &client, &server);
    close_pair(t, &client, &server);
}

static void test_boundaries(testing_t* t) {
    // Each write is one datagram, and each read gets one datagram.
    net_udp_conn client, server;
    if (!open_pair(t, loopback4(0), &client, &server)) return;
    testing_want_equal(t, net_udp_conn_write(&client, bytes(so_str("a")), NULL), NULL);
    testing_want_equal(t, net_udp_conn_write(&client, bytes(so_str("bc")), NULL), NULL);
    want_read(t, &server, so_str("a"));
    want_read(t, &server, so_str("bc"));
    close_pair(t, &client, &server);
}

static void test_empty(testing_t* t) {
    net_udp_conn client, server;
    if (!open_pair(t, loopback4(0), &client, &server)) return;
    so_int n = -1;
    testing_want_equal(t, net_udp_conn_write(&client, (so_bytes){0}, &n), NULL);
    testing_want_equal(t, n, 0);
    testing_want_equal(t, net_udp_conn_write(&client, bytes(so_str("x")), NULL), NULL);

    // An empty buffer reads nothing and leaves the datagrams queued.
    testing_want_equal(t, net_udp_conn_read(&server, (so_bytes){0}, &n), NULL);
    testing_want_equal(t, n, 0);
    want_read(t, &server, so_str(""));
    want_read(t, &server, so_str("x"));
    close_pair(t, &client, &server);
}

static void test_truncated(testing_t* t) {
    net_udp_conn client, server;
    if (!open_pair(t, loopback4(0), &client, &server)) return;
    testing_want_equal(t, net_udp_conn_write(&client, bytes(so_str("hello world")), NULL), NULL);
    testing_want_equal(t, net_udp_conn_write(&client, bytes(so_str("next")), NULL), NULL);

    // The rest of a cut datagram is lost; the next one is intact.
    so_byte buf[5];
    so_int n = -1;
    netip_addr_port from;
    testing_want_equal(t, net_udp_conn_read_from(&server, so_make_slice(so_bytes, buf), &n, &from), &net_err_msg_too_long);
    testing_want_equal(t, so_bytes_string((so_bytes){buf, n, n}), so_str("hello"));
    testing_want_true(t, netip_addr_port_equal(from, net_udp_conn_local_addr(&client)));
    want_read(t, &server, so_str("next"));
    close_pair(t, &client, &server);
}

static void test_too_long(testing_t* t) {
    // Longer than the largest UDP datagram, 65507 bytes over IPv4.
    static so_byte big[70000];
    net_udp_conn client, server;
    if (!open_pair(t, loopback4(0), &client, &server)) return;
    so_int n = -1;
    testing_want_equal(t, net_udp_conn_write(&client, so_make_slice(so_bytes, big), &n), &net_err_msg_too_long);
    testing_want_equal(t, n, 0);
    testing_want_equal(t, net_udp_conn_write_to(&server, so_make_slice(so_bytes, big), net_udp_conn_local_addr(&client), NULL),
                       &net_err_msg_too_long);
    close_pair(t, &client, &server);
}

static void test_read_deadline(testing_t* t) {
    net_udp_conn c;
    if (!testing_want_equal(t, net_listen_udp(loopback4(0), &c), NULL)) return;
    time_duration wait = 50 * time_millisecond;
    time_time start = time_now();
    testing_want_equal(t, net_udp_conn_set_read_deadline(&c, time_time_add(start, wait)), NULL);
    so_byte buf[8];
    so_int n = -1;
    testing_want_equal(t, net_udp_conn_read(&c, so_make_slice(so_bytes, buf), &n), &net_err_timeout);
    testing_want_equal(t, n, 0);
    testing_want_true(t, time_since(start) >= wait);
    net_udp_conn_close(&c);
}

static void test_listen_unspecified(testing_t* t) {
    // The zero address listens on all IPv4 interfaces, loopback included.
    net_udp_conn server, client;
    if (!testing_want_equal(t, net_listen_udp((netip_addr_port){0}, &server), NULL)) return;
    netip_addr_port addr = net_udp_conn_local_addr(&server);
    testing_want_true(t, netip_addr_equal(addr.addr, netip_ipv4_unspecified()));
    if (testing_want_equal(t, net_dial_udp(loopback4(addr.port), &client), NULL)) {
        net_udp_conn_set_deadline(&server, soon());
        net_udp_conn_set_deadline(&client, soon());
        exchange(t, &client, &server);
        net_udp_conn_close(&client);
    }
    net_udp_conn_close(&server);
}

static void test_addr_in_use(testing_t* t) {
    net_udp_conn a, b;
    if (!testing_want_equal(t, net_listen_udp(loopback4(0), &a), NULL)) return;
    testing_want_equal(t, net_listen_udp(net_udp_conn_local_addr(&a), &b), &net_err_addr_in_use);
    testing_want_true(t, !b.open);
    net_udp_conn_close(&a);
}

static void test_conn_refused(testing_t* t) {
#ifdef _WIN32
    testing_skip(t, "Windows doesn't report refused UDP datagrams");
#else
    // Find a free port, then send to it: the ICMP "port unreachable"
    // reply fails a later call on the connected socket.
    net_udp_conn l, c;
    if (!testing_want_equal(t, net_listen_udp(loopback4(0), &l), NULL)) return;
    netip_addr_port addr = net_udp_conn_local_addr(&l);
    net_udp_conn_close(&l);
    if (!testing_want_equal(t, net_dial_udp(addr, &c), NULL)) return;
    net_udp_conn_set_deadline(&c, soon());
    testing_want_equal(t, net_udp_conn_write(&c, bytes(so_str("anyone?")), NULL), NULL);
    so_byte buf[8];
    testing_want_equal(t, net_udp_conn_read(&c, so_make_slice(so_bytes, buf), NULL), &net_err_conn_refused);
    net_udp_conn_close(&c);
#endif
}

static void test_misuse(testing_t* t) {
    net_udp_conn client, server;
    if (!open_pair(t, loopback4(0), &client, &server)) return;
    netip_addr_port to = net_udp_conn_local_addr(&client);
    so_int n = -1;
    // write needs a connected socket, write_to an unconnected one.
    testing_want_equal(t, net_udp_conn_write(&server, bytes(so_str("x")), &n), &net_err_invalid);
    testing_want_equal(t, n, 0);
    testing_want_equal(t, net_udp_conn_write_to(&client, bytes(so_str("x")), to, NULL), &net_err_invalid);
    testing_want_equal(t, net_udp_conn_write_to(&server, bytes(so_str("x")), (netip_addr_port){0}, NULL), &net_err_invalid);
    // An IPv4 socket can't send to IPv6.
    netip_addr_port to6 = {netip_ipv6_loopback(), to.port};
    testing_want_equal(t, net_udp_conn_write_to(&server, bytes(so_str("x")), to6, NULL), &net_err_addr_not_avail);
    testing_want_equal(t, net_dial_udp((netip_addr_port){0}, &client), &net_err_invalid);
    net_udp_conn_close(&server);
}

static void test_not_open(testing_t* t) {
    net_udp_conn c = {0};
    so_byte buf[4];
    so_bytes p = so_make_slice(so_bytes, buf);
    netip_addr_port to = loopback4(1);
    testing_want_equal(t, net_udp_conn_read(&c, p, NULL), &net_err_invalid);
    testing_want_equal(t, net_udp_conn_read_from(&c, p, NULL, NULL), &net_err_invalid);
    testing_want_equal(t, net_udp_conn_write(&c, p, NULL), &net_err_invalid);
    testing_want_equal(t, net_udp_conn_write_to(&c, p, to, NULL), &net_err_invalid);
    testing_want_equal(t, net_udp_conn_set_deadline(&c, soon()), &net_err_invalid);
    testing_want_equal(t, net_udp_conn_close(&c), &net_err_invalid);

    if (!testing_want_equal(t, net_listen_udp(loopback4(0), &c), NULL)) return;
    testing_want_equal(t, net_udp_conn_close(&c), NULL);
    testing_want_equal(t, net_udp_conn_read(&c, p, NULL), &net_err_closed);
    testing_want_equal(t, net_udp_conn_write_to(&c, p, to, NULL), &net_err_closed);
    testing_want_equal(t, net_udp_conn_set_read_deadline(&c, soon()), &net_err_closed);
    testing_want_equal(t, net_udp_conn_set_write_deadline(&c, soon()), &net_err_closed);
    testing_want_equal(t, net_udp_conn_close(&c), &net_err_closed);
}

static const testing_test tests[] = {
    {"exchange", test_exchange},
    {"ipv6", test_ipv6},
    {"boundaries", test_boundaries},
    {"empty", test_empty},
    {"truncated", test_truncated},
    {"too_long", test_too_long},
    {"read_deadline", test_read_deadline},
    {"listen_unspecified", test_listen_unspecified},
    {"addr_in_use", test_addr_in_use},
    {"conn_refused", test_conn_refused},
    {"misuse", test_misuse},
    {"not_open", test_not_open},
};

const testing_suite net_udp_tests = {"net_udp", tests, so_countof(tests)};

#endif  // __STDC_HOSTED__
