#if __STDC_HOSTED__

#include "so/filepath/filepath.h"
#include "so/net/net.h"
#include "so/os/os.h"
#include "so/strconv/strconv.h"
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

static void example_tcp(testing_t* t) {
    // Listen on a free loopback port.
    netip_addr_port laddr = netip_must_parse_addr_port(so_str("127.0.0.1:0"));
    net_tcp_listener ln;
    so_error* err = net_listen_tcp(laddr, &ln);
    if (!testing_want_equal(t, err, NULL)) return;

    // Connect to it and accept the connection.
    net_tcp_conn client, server;
    err = net_dial_tcp(net_tcp_listener_addr(&ln), &client);
    testing_want_equal(t, err, NULL);
    err = net_tcp_listener_accept(&ln, &server);
    testing_want_equal(t, err, NULL);

    // Send a message and receive it.
    io_write_string(net_tcp_conn_as_writer(&client), so_str("hello"), NULL);
    so_byte buf[16];
    so_int n;
    net_tcp_conn_read(&server, so_make_slice(so_bytes, buf), &n);
    testing_want_equal(t, so_bytes_string((so_bytes){buf, n, n}), so_str("hello"));

    net_tcp_conn_close(&client);
    net_tcp_conn_close(&server);
    net_tcp_listener_close(&ln);
}

static void example_udp(testing_t* t) {
    // Listen on a free loopback port.
    netip_addr_port laddr = netip_must_parse_addr_port(so_str("127.0.0.1:0"));
    net_udp_conn server;
    so_error* err = net_listen_udp(laddr, &server);
    if (!testing_want_equal(t, err, NULL)) return;

    // Send a datagram to it from a connected socket.
    net_udp_conn client;
    err = net_dial_udp(net_udp_conn_local_addr(&server), &client);
    testing_want_equal(t, err, NULL);
    so_byte msg[] = {'h', 'i'};
    net_udp_conn_write(&client, so_make_slice(so_bytes, msg), NULL);

    // Receive it, and reply to the sender.
    so_byte buf[16];
    so_int n;
    netip_addr_port from;
    net_udp_conn_read_from(&server, so_make_slice(so_bytes, buf), &n, &from);
    testing_want_equal(t, so_bytes_string((so_bytes){buf, n, n}), so_str("hi"));
    net_udp_conn_write_to(&server, (so_bytes){buf, n, n}, from, NULL);
    net_udp_conn_read(&client, so_make_slice(so_bytes, buf), &n);
    testing_want_equal(t, so_bytes_string((so_bytes){buf, n, n}), so_str("hi"));

    net_udp_conn_close(&client);
    net_udp_conn_close(&server);
}

static void example_lookup_host(testing_t* t) {
    netip_addr ips[4];
    so_int n;
    so_error* err = net_lookup_host(so_make_slice(netip_addrs, ips), so_str("localhost"), &n);
    testing_want_equal(t, err, NULL);
    for (so_int i = 0; i < n; i++) {
        testing_want_true(t, netip_addr_is_loopback(ips[i]));
    }
}

static void example_dial_tcp_host(testing_t* t) {
#ifdef _WIN32
    testing_skip(t, "flaky");
    return;
#endif
    // Listen on localhost.
    netip_addr_port addr = netip_must_parse_addr_port(so_str("127.0.0.1:5919"));
    net_tcp_listener ln;
    so_error* err = net_listen_tcp(addr, &ln);
    if (!testing_want_equal(t, err, NULL)) return;

    // Dial by name.
    net_tcp_conn conn;
    err = net_dial_tcp_host(so_str("localhost:5919"), 5 * time_second, &conn);
    testing_want_equal(t, err, NULL);
    net_tcp_conn_close(&conn);
    net_tcp_listener_close(&ln);
}

static void example_unix(testing_t* t) {
    // Put the socket file in a new temporary directory.
    mem_allocator* a = &mem_system;
    static so_byte buf[os_max_path_len];
    so_string dir;
    so_error* err = os_mkdir_temp(so_make_slice(so_bytes, buf), so_str(""), so_str("example-*"), &dir);
    if (!testing_want_equal(t, err, NULL)) return;
    so_string elems[] = {dir, so_str("echo.sock")};
    so_string path = filepath_join(a, so_make_slice(so_strings, elems));

    // Listen on the path and connect to it.
    net_unix_listener ln;
    err = net_listen_unix(path, &ln);
#ifdef _WIN32
    if (err != NULL) testing_skip(t, "no Unix sockets");
#endif
    if (err != NULL) {
        mem_delete_string(a, path);
        os_remove(dir);
        return;
    }

    // Create the client and the server.
    net_unix_conn client, server;
    err = net_dial_unix(path, &client);
    testing_want_equal(t, err, NULL);
    err = net_unix_listener_accept(&ln, &server);
    testing_want_equal(t, err, NULL);

    // Send a message and receive it.
    io_write_string(net_unix_conn_as_writer(&client), so_str("hello"), NULL);
    so_byte msg[16];
    so_int n;
    net_unix_conn_read(&server, so_make_slice(so_bytes, msg), &n);
    testing_want_equal(t, so_bytes_string((so_bytes){msg, n, n}), so_str("hello"));

    net_unix_conn_close(&client);
    net_unix_conn_close(&server);
    // Closing the listener removes the socket file.
    net_unix_listener_close(&ln);

    mem_delete_string(a, path);
    os_remove(dir);
}

static const testing_test tests[] = {
    {"split_host_port", example_split_host_port},
    {"join_host_port", example_join_host_port},
    {"tcp", example_tcp},
    {"udp", example_udp},
    {"lookup_host", example_lookup_host},
    {"dial_tcp_host", example_dial_tcp_host},
    {"unix", example_unix},
};

const testing_suite net_examples = {"net_examples", tests, so_countof(tests)};

#endif  // __STDC_HOSTED__
