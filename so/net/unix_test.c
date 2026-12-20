#if __STDC_HOSTED__

#include "so/io/io.h"
#include "so/net/net.h"
#include "so/os/os.h"
#include "so/testing/testing.h"

#include <string.h>

// Each test works in a new temporary directory, which it removes at the
// end. Like the TCP tests, all tests run in one thread: a dial completes
// through the listener's backlog before the accept.

// sock_dir holds a test's temporary directory and the path of a file in it.
typedef struct sock_dir {
    so_byte dir_buf[os_max_path_len];
    so_byte path_buf[os_max_path_len];
    so_string dir;
} sock_dir;

// make_dir creates d's temporary directory.
static bool make_dir(testing_t* t, sock_dir* d) {
    return testing_want_equal(t, os_mkdir_temp(so_make_slice(so_bytes, d->dir_buf), so_str(""), so_str("net-*"), &d->dir), NULL);
}

// remove_dir removes d's directory, which must be empty.
static void remove_dir(testing_t* t, sock_dir* d) {
    testing_want_equal(t, os_remove(d->dir), NULL);
}

// path_of returns the path of the file name in d's directory. The result
// is valid until the next call.
static so_string path_of(sock_dir* d, const char* name) {
    so_int n = d->dir.len;
    memcpy(d->path_buf, d->dir.data, (size_t)n);
    d->path_buf[n++] = '/';
    size_t len = strlen(name);
    memcpy(d->path_buf + n, name, len);
    return (so_string){d->path_buf, n + (so_int)len};
}

// listen_at listens on the path of name in d's directory. On Windows, it
// skips the test if listening fails: Unix sockets need Windows 10 1803 or
// later, and wine has none.
static bool listen_at(testing_t* t, sock_dir* d, const char* name, net_unix_listener* l) {
    so_error* err = net_listen_unix(path_of(d, name), l);
#ifdef _WIN32
    if (err != NULL) {
        testing_skip(t, "no Unix sockets");
        return false;
    }
#endif
    return testing_want_equal(t, err, NULL);
}

// exists reports whether the file at path exists.
static bool exists(so_string path) {
    os_file_info fi;
    return os_stat(path, &fi) == NULL;
}

// open_pair connects client and server through l.
static bool open_pair(testing_t* t, net_unix_listener* l, net_unix_conn* client, net_unix_conn* server) {
    return testing_want_equal(t, net_dial_unix(net_unix_listener_addr(l), client), NULL) &&
           testing_want_equal(t, net_unix_listener_accept(l, server), NULL);
}

// exchange sends a message each way between a and b.
static void exchange(testing_t* t, net_unix_conn* a, net_unix_conn* b) {
    so_byte buf[16];
    so_int n;
    testing_want_equal(t, io_write_string(net_unix_conn_as_writer(a), so_str("ping"), &n), NULL);
    testing_want_equal(t, n, 4);
    testing_want_equal(t, io_read_full(net_unix_conn_as_reader(b), (so_bytes){buf, 4, 4}, &n), NULL);
    testing_want_equal(t, so_bytes_string((so_bytes){buf, n, n}), so_str("ping"));
    testing_want_equal(t, io_write_string(net_unix_conn_as_writer(b), so_str("pong!"), NULL), NULL);
    testing_want_equal(t, io_read_full(net_unix_conn_as_reader(a), (so_bytes){buf, 5, 5}, &n), NULL);
    testing_want_equal(t, so_bytes_string((so_bytes){buf, n, n}), so_str("pong!"));
}

static void test_dial_accept(testing_t* t) {
    static sock_dir d;
    if (!make_dir(t, &d)) return;
    net_unix_listener l;
    if (listen_at(t, &d, "a.sock", &l)) {
        so_string path = path_of(&d, "a.sock");
        testing_want_equal(t, net_unix_listener_addr(&l), path);
        testing_want_true(t, exists(path));
        net_unix_conn client, server;
        if (open_pair(t, &l, &client, &server)) {
            // The dialer is unnamed: only the listener's path shows.
            testing_want_equal(t, net_unix_conn_remote_addr(&client), path);
            testing_want_equal(t, net_unix_conn_local_addr(&client), so_str(""));
            testing_want_equal(t, net_unix_conn_local_addr(&server), path);
            testing_want_equal(t, net_unix_conn_remote_addr(&server), so_str(""));
            exchange(t, &client, &server);
            // Closing one end gives the other end EOF.
            testing_want_equal(t, net_unix_conn_close(&client), NULL);
            so_byte buf[4];
            so_int n = -1;
            testing_want_equal(t, net_unix_conn_read(&server, so_make_slice(so_bytes, buf), &n), &io_eof);
            testing_want_equal(t, n, 0);
            testing_want_equal(t, net_unix_conn_close(&server), NULL);
        }
        // Closing the listener removes the socket file.
        testing_want_equal(t, net_unix_listener_close(&l), NULL);
        testing_want_true(t, !exists(path));
    }
    remove_dir(t, &d);
}

static void test_large_write(testing_t* t) {
    // The write must fit the socket buffers, since nothing reads until it
    // returns.
    static sock_dir d;
    if (!make_dir(t, &d)) return;
    net_unix_listener l;
    if (listen_at(t, &d, "a.sock", &l)) {
        net_unix_conn client, server;
        if (open_pair(t, &l, &client, &server)) {
            static so_byte out[8192], in[8192];
            for (so_int i = 0; i < so_countof(out); i++) out[i] = (so_byte)(i * 7);
            so_int n;
            testing_want_equal(t, net_unix_conn_write(&client, so_make_slice(so_bytes, out), &n), NULL);
            testing_want_equal(t, n, so_countof(out));
            testing_want_equal(t, io_read_full(net_unix_conn_as_reader(&server), so_make_slice(so_bytes, in), &n), NULL);
            testing_want_equal(t, n, so_countof(in));
            testing_want_true(t, memcmp(out, in, sizeof out) == 0);
            net_unix_conn_close(&client);
            net_unix_conn_close(&server);
        }
        net_unix_listener_close(&l);
    }
    remove_dir(t, &d);
}

// short_wait is the timeout of deadline tests.
#define short_wait (50 * time_millisecond)

static void test_deadlines(testing_t* t) {
    static sock_dir d;
    if (!make_dir(t, &d)) return;
    net_unix_listener l;
    if (listen_at(t, &d, "a.sock", &l)) {
        // Nobody dials: the accept times out.
        net_unix_conn client, server;
        time_time start = time_now();
        testing_want_equal(t, net_unix_listener_set_deadline(&l, time_time_add(start, short_wait)), NULL);
        testing_want_equal(t, net_unix_listener_accept(&l, &server), &net_err_timeout);
        testing_want_true(t, !server.open);
        testing_want_true(t, time_since(start) >= short_wait);
        testing_want_equal(t, net_unix_listener_set_deadline(&l, (time_time){0}), NULL);
        if (open_pair(t, &l, &client, &server)) {
            // Nothing to read: the read times out, and a later deadline
            // makes the connection usable again.
            so_byte buf[8];
            start = time_now();
            testing_want_equal(t, net_unix_conn_set_read_deadline(&server, time_time_add(start, short_wait)), NULL);
            testing_want_equal(t, net_unix_conn_read(&server, so_make_slice(so_bytes, buf), NULL), &net_err_timeout);
            testing_want_true(t, time_since(start) >= short_wait);
            testing_want_equal(t, net_unix_conn_set_deadline(&server, time_time_add(time_now(), time_second)), NULL);
            exchange(t, &client, &server);
            net_unix_conn_close(&client);
            net_unix_conn_close(&server);
        }
        net_unix_listener_close(&l);
    }
    remove_dir(t, &d);
}

static void test_not_exist(testing_t* t) {
    static sock_dir d;
    if (!make_dir(t, &d)) return;
    net_unix_listener l, l2;
    if (listen_at(t, &d, "a.sock", &l)) {
        net_unix_conn c;
        testing_want_equal(t, net_dial_unix(path_of(&d, "b.sock"), &c), &net_err_not_exist);
        testing_want_true(t, !c.open);
        testing_want_equal(t, net_dial_unix(path_of(&d, "none/a.sock"), &c), &net_err_not_exist);
        testing_want_equal(t, net_listen_unix(path_of(&d, "none/a.sock"), &l2), &net_err_not_exist);
        testing_want_true(t, !l2.open);
        net_unix_listener_close(&l);
    }
    remove_dir(t, &d);
}

static void test_stale_file(testing_t* t) {
    // A socket file whose listener has gone refuses connections and is in
    // the way of a new listener. Renaming the file before closing the
    // listener leaves it behind.
    static sock_dir d;
    if (!make_dir(t, &d)) return;
    net_unix_listener l;
    if (listen_at(t, &d, "a.sock", &l)) {
        static so_byte old_buf[os_max_path_len];
        so_string old = path_of(&d, "a.sock");
        memcpy(old_buf, old.data, (size_t)old.len);
        old.data = old_buf;
        so_string path = path_of(&d, "stale.sock");
        testing_want_equal(t, os_rename(old, path), NULL);
        net_unix_listener_close(&l);
        testing_want_true(t, exists(path));
        net_unix_conn c;
        testing_want_equal(t, net_dial_unix(path, &c), &net_err_conn_refused);
        testing_want_true(t, !c.open);
        testing_want_equal(t, net_listen_unix(path, &l), &net_err_addr_in_use);
        // Once the file is removed, listening works.
        testing_want_equal(t, os_remove(path), NULL);
        if (testing_want_equal(t, net_listen_unix(path, &l), NULL)) net_unix_listener_close(&l);
    }
    remove_dir(t, &d);
}

static void test_addr_in_use(testing_t* t) {
    static sock_dir d;
    if (!make_dir(t, &d)) return;
    net_unix_listener l, l2;
    if (listen_at(t, &d, "a.sock", &l)) {
        so_string path = path_of(&d, "a.sock");
        testing_want_equal(t, net_listen_unix(path, &l2), &net_err_addr_in_use);
        testing_want_true(t, !l2.open);
        // The failed listen leaves the first listener's file alone.
        testing_want_true(t, exists(path));
        net_unix_conn client, server;
        if (open_pair(t, &l, &client, &server)) {
            net_unix_conn_close(&client);
            net_unix_conn_close(&server);
        }
        // Any existing file is in the way, not just a socket.
        so_string file = path_of(&d, "file");
        testing_want_equal(t, os_write_file(file, so_string_bytes(so_str("x")), 0600), NULL);
        testing_want_equal(t, net_listen_unix(file, &l2), &net_err_addr_in_use);
        testing_want_true(t, exists(file));
        os_remove(file);
        net_unix_listener_close(&l);
    }
    remove_dir(t, &d);
}

static void test_invalid_path(testing_t* t) {
    static char long_path[net_max_unix_path_len + 2];
    memset(long_path, 'a', net_max_unix_path_len + 1);
    so_string paths[] = {so_str(""), so_make_string(long_path), so_str("a\0b")};
    for (so_int i = 0; i < so_countof(paths); i++) {
        testing_row(t, i);
        net_unix_conn c;
        net_unix_listener l;
        testing_want_equal(t, net_dial_unix(paths[i], &c), &net_err_invalid);
        testing_want_equal(t, net_listen_unix(paths[i], &l), &net_err_invalid);
    }
}

static void test_not_open(testing_t* t) {
    so_byte buf[4];
    so_int n = -1;
    time_time d = time_now();
    net_unix_conn c = {0};
    testing_want_equal(t, net_unix_conn_read(&c, so_make_slice(so_bytes, buf), &n), &net_err_invalid);
    testing_want_equal(t, n, 0);
    testing_want_equal(t, net_unix_conn_write(&c, so_make_slice(so_bytes, buf), NULL), &net_err_invalid);
    testing_want_equal(t, net_unix_conn_set_deadline(&c, d), &net_err_invalid);
    testing_want_equal(t, net_unix_conn_set_read_deadline(&c, d), &net_err_invalid);
    testing_want_equal(t, net_unix_conn_set_write_deadline(&c, d), &net_err_invalid);
    testing_want_equal(t, net_unix_conn_close(&c), &net_err_invalid);
    testing_want_equal(t, net_unix_conn_local_addr(&c), so_str(""));
    net_unix_listener l = {0};
    testing_want_equal(t, net_unix_listener_accept(&l, &c), &net_err_invalid);
    testing_want_equal(t, net_unix_listener_set_deadline(&l, d), &net_err_invalid);
    testing_want_equal(t, net_unix_listener_close(&l), &net_err_invalid);
    testing_want_equal(t, net_unix_listener_addr(&l), so_str(""));
}

static void test_closed(testing_t* t) {
    static sock_dir d;
    if (!make_dir(t, &d)) return;
    net_unix_listener l;
    if (listen_at(t, &d, "a.sock", &l)) {
        so_string path = path_of(&d, "a.sock");
        net_unix_conn client, server;
        if (open_pair(t, &l, &client, &server)) {
            testing_want_equal(t, net_unix_conn_close(&client), NULL);
            so_byte buf[4];
            testing_want_equal(t, net_unix_conn_read(&client, so_make_slice(so_bytes, buf), NULL), &net_err_closed);
            testing_want_equal(t, net_unix_conn_write(&client, so_make_slice(so_bytes, buf), NULL), &net_err_closed);
            testing_want_equal(t, net_unix_conn_set_deadline(&client, time_now()), &net_err_closed);
            testing_want_equal(t, net_unix_conn_close(&client), &net_err_closed);
            // The addresses stay readable.
            testing_want_equal(t, net_unix_conn_remote_addr(&client), path);
            net_unix_conn_close(&server);
        }
        testing_want_equal(t, net_unix_listener_close(&l), NULL);
        net_unix_conn c;
        testing_want_equal(t, net_unix_listener_accept(&l, &c), &net_err_closed);
        testing_want_equal(t, net_unix_listener_close(&l), &net_err_closed);
        testing_want_equal(t, net_unix_listener_addr(&l), path);
    }
    remove_dir(t, &d);
}

static const testing_test tests[] = {
    {"dial_accept", test_dial_accept},
    {"large_write", test_large_write},
    {"deadlines", test_deadlines},
    {"not_exist", test_not_exist},
    {"stale_file", test_stale_file},
    {"addr_in_use", test_addr_in_use},
    {"invalid_path", test_invalid_path},
    {"not_open", test_not_open},
    {"closed", test_closed},
};

const testing_suite net_unix_tests = {"net_unix", tests, so_countof(tests)};

#endif  // __STDC_HOSTED__
