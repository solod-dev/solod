#if __STDC_HOSTED__

#include "so/io/io.h"
#include "so/net/net.h"
#include "so/testing/testing.h"

#ifdef _WIN32
#include <windows.h>

// on_wine reports whether the test is running under Wine.
static bool on_wine(void) {
    HMODULE ntdll = GetModuleHandleA("ntdll.dll");
    return ntdll != NULL && GetProcAddress(ntdll, "wine_get_version") != NULL;
}
#else
static bool on_wine(void) {
    return false;
}
#endif

// All tests run in one thread over loopback: a dial completes through the
// listener's backlog before the accept.

// loopback4 returns 127.0.0.1 with the given port.
static netip_addr_port loopback4(uint16_t port) {
    return (netip_addr_port){netip_must_parse_addr(so_str("127.0.0.1")), port};
}

// open_pair connects client and server through l.
static bool open_pair(testing_t* t, net_tcp_listener* l, net_tcp_conn* client, net_tcp_conn* server) {
    return testing_want_equal(t, net_dial_tcp(net_tcp_listener_addr(l), client), NULL) &&
           testing_want_equal(t, net_tcp_listener_accept(l, server), NULL);
}

// exchange sends a message each way between a and b.
static void exchange(testing_t* t, net_tcp_conn* a, net_tcp_conn* b) {
    so_byte buf[16];
    so_int n;
    testing_want_equal(t, io_write_string(net_tcp_conn_as_writer(a), so_str("ping"), &n), NULL);
    testing_want_equal(t, n, 4);
    testing_want_equal(t, io_read_full(net_tcp_conn_as_reader(b), (so_bytes){buf, 4, 4}, &n), NULL);
    testing_want_equal(t, so_bytes_string((so_bytes){buf, n, n}), so_str("ping"));
    testing_want_equal(t, io_write_string(net_tcp_conn_as_writer(b), so_str("pong!"), NULL), NULL);
    testing_want_equal(t, io_read_full(net_tcp_conn_as_reader(a), (so_bytes){buf, 5, 5}, &n), NULL);
    testing_want_equal(t, so_bytes_string((so_bytes){buf, n, n}), so_str("pong!"));
}

static void test_dial_accept(testing_t* t) {
    net_tcp_listener l;
    if (!testing_want_equal(t, net_listen_tcp(loopback4(0), &l), NULL)) return;
    netip_addr_port laddr = net_tcp_listener_addr(&l);
    testing_want_true(t, netip_addr_equal(laddr.addr, loopback4(0).addr));
    testing_want_true(t, laddr.port != 0);

    net_tcp_conn client, server;
    if (open_pair(t, &l, &client, &server)) {
        // Each end's local address is the other's remote address.
        testing_want_true(t, netip_addr_port_equal(net_tcp_conn_remote_addr(&client), laddr));
        testing_want_true(t, netip_addr_port_equal(net_tcp_conn_local_addr(&server), laddr));
        // Wine's getsockname returns port 0 for an unbound connected TCP socket.
        if (!on_wine()) {
            testing_want_true(t, netip_addr_port_equal(net_tcp_conn_local_addr(&client), net_tcp_conn_remote_addr(&server)));
            testing_want_true(t, net_tcp_conn_local_addr(&client).port != 0);
        }
        exchange(t, &client, &server);

        // Closing one end gives the other end EOF.
        testing_want_equal(t, net_tcp_conn_close(&client), NULL);
        so_byte buf[4];
        so_int n = -1;
        testing_want_equal(t, net_tcp_conn_read(&server, so_make_slice(so_bytes, buf), &n), &io_eof);
        testing_want_equal(t, n, 0);
        testing_want_equal(t, net_tcp_conn_close(&server), NULL);
    }
    testing_want_equal(t, net_tcp_listener_close(&l), NULL);
}

static void test_ipv6(testing_t* t) {
    net_tcp_listener l;
    netip_addr_port addr = {netip_ipv6_loopback(), 0};
    if (net_listen_tcp(addr, &l) != NULL) {
        testing_skip(t, "no IPv6 loopback");
        return;
    }
    testing_want_true(t, netip_addr_equal(net_tcp_listener_addr(&l).addr, addr.addr));
    net_tcp_conn client, server;
    if (open_pair(t, &l, &client, &server)) {
        testing_want_true(t, netip_addr_is6(net_tcp_conn_local_addr(&client).addr));
        exchange(t, &client, &server);
        net_tcp_conn_close(&client);
        net_tcp_conn_close(&server);
    }
    net_tcp_listener_close(&l);
}

static void test_listen_unspecified(testing_t* t) {
    // The zero address listens on all IPv4 interfaces, loopback included.
    net_tcp_listener l;
    if (!testing_want_equal(t, net_listen_tcp((netip_addr_port){0}, &l), NULL)) return;
    netip_addr_port addr = net_tcp_listener_addr(&l);
    testing_want_true(t, netip_addr_equal(addr.addr, netip_ipv4_unspecified()));
    net_tcp_conn client, server;
    if (testing_want_equal(t, net_dial_tcp(loopback4(addr.port), &client), NULL)) {
        testing_want_equal(t, net_tcp_listener_accept(&l, &server), NULL);
        exchange(t, &client, &server);
        net_tcp_conn_close(&client);
        net_tcp_conn_close(&server);
    }
    net_tcp_listener_close(&l);
}

static void test_conn_refused(testing_t* t) {
    if (on_wine()) {
        testing_skip(t, "wine select misses refused connect");
        return;
    }
    // Find a free port, then stop listening on it.
    net_tcp_listener l;
    if (!testing_want_equal(t, net_listen_tcp(loopback4(0), &l), NULL)) return;
    netip_addr_port addr = net_tcp_listener_addr(&l);
    net_tcp_listener_close(&l);
    net_tcp_conn c;
    testing_want_equal(t, net_dial_tcp(addr, &c), &net_err_conn_refused);
    testing_want_true(t, !c.open);
}

static void test_addr_in_use(testing_t* t) {
    net_tcp_listener l1, l2;
    if (!testing_want_equal(t, net_listen_tcp(loopback4(0), &l1), NULL)) return;
    testing_want_equal(t, net_listen_tcp(net_tcp_listener_addr(&l1), &l2), &net_err_addr_in_use);
    testing_want_true(t, !l2.open);
    net_tcp_listener_close(&l1);
}

static void test_broken_pipe(testing_t* t) {
    net_tcp_listener l;
    if (!testing_want_equal(t, net_listen_tcp(loopback4(0), &l), NULL)) return;
    net_tcp_conn client, server;
    if (open_pair(t, &l, &client, &server)) {
        net_tcp_conn_close(&server);
        // The first writes may succeed before the reset arrives; later
        // ones fail, without SIGPIPE killing the process.
        so_error* err = NULL;
        for (int i = 0; i < 1000 && err == NULL; i++) {
            err = io_write_string(net_tcp_conn_as_writer(&client), so_str("x"), NULL);
        }
        testing_want_true(t, err == &net_err_broken_pipe || err == &net_err_conn_reset || err == &net_err_conn_aborted);
        net_tcp_conn_close(&client);
    }
    net_tcp_listener_close(&l);
}

static void test_invalid(testing_t* t) {
    net_tcp_conn c;
    testing_want_equal(t, net_dial_tcp((netip_addr_port){0}, &c), &net_err_invalid);

    // The zero values are not open.
    so_byte buf[4];
    so_int n = -1;
    net_tcp_conn zc = {0};
    testing_want_equal(t, net_tcp_conn_read(&zc, so_make_slice(so_bytes, buf), &n), &net_err_invalid);
    testing_want_equal(t, n, 0);
    testing_want_equal(t, net_tcp_conn_write(&zc, so_make_slice(so_bytes, buf), NULL), &net_err_invalid);
    testing_want_equal(t, net_tcp_conn_close(&zc), &net_err_invalid);
    net_tcp_listener zl = {0};
    testing_want_equal(t, net_tcp_listener_accept(&zl, &c), &net_err_invalid);
    testing_want_equal(t, net_tcp_listener_close(&zl), &net_err_invalid);
}

static void test_closed(testing_t* t) {
    net_tcp_listener l;
    if (!testing_want_equal(t, net_listen_tcp(loopback4(0), &l), NULL)) return;
    net_tcp_conn client, server;
    if (open_pair(t, &l, &client, &server)) {
        testing_want_equal(t, net_tcp_conn_close(&client), NULL);
        so_byte buf[4];
        testing_want_equal(t, net_tcp_conn_read(&client, so_make_slice(so_bytes, buf), NULL), &net_err_closed);
        testing_want_equal(t, net_tcp_conn_write(&client, so_make_slice(so_bytes, buf), NULL), &net_err_closed);
        testing_want_equal(t, net_tcp_conn_close(&client), &net_err_closed);
        // The addresses stay readable.
        testing_want_true(t, netip_addr_port_equal(net_tcp_conn_remote_addr(&client), net_tcp_listener_addr(&l)));
        net_tcp_conn_close(&server);
    }
    testing_want_equal(t, net_tcp_listener_close(&l), NULL);
    net_tcp_conn c;
    testing_want_equal(t, net_tcp_listener_accept(&l, &c), &net_err_closed);
    testing_want_equal(t, net_tcp_listener_close(&l), &net_err_closed);
}

static void test_large_write(testing_t* t) {
    // A write of several segments arrives whole and in order. It must fit
    // the loopback buffers, since nothing reads until it returns.
    net_tcp_listener l;
    if (!testing_want_equal(t, net_listen_tcp(loopback4(0), &l), NULL)) return;
    net_tcp_conn client, server;
    if (open_pair(t, &l, &client, &server)) {
        static so_byte out[8192], in[8192];
        for (so_int i = 0; i < so_countof(out); i++) out[i] = (so_byte)(i * 7);
        so_int n;
        testing_want_equal(t, net_tcp_conn_write(&client, so_make_slice(so_bytes, out), &n), NULL);
        testing_want_equal(t, n, so_countof(out));
        testing_want_equal(t, io_read_full(net_tcp_conn_as_reader(&server), so_make_slice(so_bytes, in), &n), NULL);
        testing_want_equal(t, n, so_countof(in));
        testing_want_true(t, memcmp(out, in, sizeof out) == 0);
        net_tcp_conn_close(&client);
        net_tcp_conn_close(&server);
    }
    net_tcp_listener_close(&l);
}

// --- Deadlines ---

// short_wait is the timeout of deadline tests: long enough to measure,
// short enough to keep the tests fast.
#define short_wait (50 * time_millisecond)

// soon returns the time short_wait from now.
static time_time soon(void) {
    return time_time_add(time_now(), short_wait);
}

static void test_read_deadline(testing_t* t) {
    net_tcp_listener l;
    if (!testing_want_equal(t, net_listen_tcp(loopback4(0), &l), NULL)) return;
    net_tcp_conn client, server;
    if (open_pair(t, &l, &client, &server)) {
        // Nothing to read: the read times out, no earlier than the deadline.
        so_byte buf[8];
        so_int n = -1;
        time_time start = time_now();
        testing_want_equal(t, net_tcp_conn_set_read_deadline(&server, soon()), NULL);
        testing_want_equal(t, net_tcp_conn_read(&server, so_make_slice(so_bytes, buf), &n), &net_err_timeout);
        testing_want_equal(t, n, 0);
        testing_want_true(t, time_since(start) >= short_wait);

        // A later deadline makes the connection usable again.
        testing_want_equal(t, net_tcp_conn_set_read_deadline(&server, soon()), NULL);
        exchange(t, &client, &server);

        // An expired deadline fails even with data waiting; the zero
        // deadline turns timeouts off.
        testing_want_equal(t, io_write_string(net_tcp_conn_as_writer(&client), so_str("data"), NULL), NULL);
        testing_want_equal(t, net_tcp_conn_set_read_deadline(&server, time_time_add(time_now(), -time_second)), NULL);
        testing_want_equal(t, net_tcp_conn_read(&server, so_make_slice(so_bytes, buf), NULL), &net_err_timeout);
        testing_want_equal(t, net_tcp_conn_set_read_deadline(&server, (time_time){0}), NULL);
        testing_want_equal(t, io_read_full(net_tcp_conn_as_reader(&server), (so_bytes){buf, 4, 4}, &n), NULL);
        testing_want_equal(t, so_bytes_string((so_bytes){buf, n, n}), so_str("data"));
        net_tcp_conn_close(&client);
        net_tcp_conn_close(&server);
    }
    net_tcp_listener_close(&l);
}

static void test_write_deadline(testing_t* t) {
    net_tcp_listener l;
    if (!testing_want_equal(t, net_listen_tcp(loopback4(0), &l), NULL)) return;
    net_tcp_conn client, server;
    if (open_pair(t, &l, &client, &server)) {
        // Nobody reads, so the socket buffers fill up and a write times
        // out, reporting the bytes it wrote.
        static so_byte chunk[64 * 1024];
        testing_want_equal(t, net_tcp_conn_set_deadline(&client, soon()), NULL);
        so_error* err = NULL;
        int64_t total = 0;
        for (int i = 0; i < 100000 && err == NULL; i++) {
            so_int n = 0;
            err = net_tcp_conn_write(&client, so_make_slice(so_bytes, chunk), &n);
            total += n;
        }
        testing_want_equal(t, err, &net_err_timeout);
        testing_want_true(t, total > 0);
        net_tcp_conn_close(&client);
        net_tcp_conn_close(&server);
    }
    net_tcp_listener_close(&l);
}

static void test_accept_deadline(testing_t* t) {
    net_tcp_listener l;
    if (!testing_want_equal(t, net_listen_tcp(loopback4(0), &l), NULL)) return;
    net_tcp_conn c;
    time_time start = time_now();
    testing_want_equal(t, net_tcp_listener_set_deadline(&l, soon()), NULL);
    testing_want_equal(t, net_tcp_listener_accept(&l, &c), &net_err_timeout);
    testing_want_true(t, !c.open);
    testing_want_true(t, time_since(start) >= short_wait);

    // The listener still accepts.
    net_tcp_conn client;
    if (testing_want_equal(t, net_dial_tcp(net_tcp_listener_addr(&l), &client), NULL)) {
        testing_want_equal(t, net_tcp_listener_set_deadline(&l, soon()), NULL);
        testing_want_equal(t, net_tcp_listener_accept(&l, &c), NULL);
        net_tcp_conn_close(&c);
        net_tcp_conn_close(&client);
    }
    net_tcp_listener_close(&l);
}

static void test_dial_timeout(testing_t* t) {
    net_tcp_listener l;
    if (!testing_want_equal(t, net_listen_tcp(loopback4(0), &l), NULL)) return;
    netip_addr_port addr = net_tcp_listener_addr(&l);
    net_tcp_conn client, server;
    if (testing_want_equal(t, net_dial_tcp_timeout(addr, time_second, &client), NULL)) {
        testing_want_equal(t, net_tcp_listener_accept(&l, &server), NULL);
        exchange(t, &client, &server);
        net_tcp_conn_close(&client);
        net_tcp_conn_close(&server);
    }
    net_tcp_listener_close(&l);
    // Wine's select misses the refused connect wakeup and times out instead.
    // Windows retries TCP SYN on loopback for ~1-2s before refusing.
    if (!on_wine()) {
        testing_want_equal(t, net_dial_tcp_timeout(addr, 5 * time_second, &client), &net_err_conn_refused);
    }
    testing_want_equal(t, net_dial_tcp_timeout((netip_addr_port){0}, time_second, &client), &net_err_invalid);
}

static void test_deadline_not_open(testing_t* t) {
    net_tcp_conn c = {0};
    net_tcp_listener l = {0};
    time_time d = soon();
    testing_want_equal(t, net_tcp_conn_set_deadline(&c, d), &net_err_invalid);
    testing_want_equal(t, net_tcp_conn_set_read_deadline(&c, d), &net_err_invalid);
    testing_want_equal(t, net_tcp_conn_set_write_deadline(&c, d), &net_err_invalid);
    testing_want_equal(t, net_tcp_listener_set_deadline(&l, d), &net_err_invalid);
    c.closed = true;
    l.closed = true;
    testing_want_equal(t, net_tcp_conn_set_deadline(&c, d), &net_err_closed);
    testing_want_equal(t, net_tcp_listener_set_deadline(&l, d), &net_err_closed);
}

static const testing_test tests[] = {
    {"dial_accept", test_dial_accept},
    {"ipv6", test_ipv6},
    {"listen_unspecified", test_listen_unspecified},
    {"conn_refused", test_conn_refused},
    {"addr_in_use", test_addr_in_use},
    {"broken_pipe", test_broken_pipe},
    {"invalid", test_invalid},
    {"closed", test_closed},
    {"large_write", test_large_write},
    {"read_deadline", test_read_deadline},
    {"write_deadline", test_write_deadline},
    {"accept_deadline", test_accept_deadline},
    {"dial_timeout", test_dial_timeout},
    {"deadline_not_open", test_deadline_not_open},
};

const testing_suite net_tcp_tests = {"net_tcp", tests, so_countof(tests)};

#endif  // __STDC_HOSTED__
