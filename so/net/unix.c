// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#if __STDC_HOSTED__

#include "so/net/net.h"
#include "so/net/sys.h"

#include <string.h>

// copy_path stores path in buf as a NUL-terminated string, or returns
// net_err_invalid if path is empty, too long or contains a NUL byte.
static so_error* copy_path(so_string path, char buf[net_max_unix_path_len + 1]) {
    if (path.len == 0 || path.len > net_max_unix_path_len) return &net_err_invalid;
    if (memchr(path.data, 0, (size_t)path.len) != NULL) return &net_err_invalid;
    memcpy(buf, path.data, (size_t)path.len);
    buf[path.len] = 0;
    return NULL;
}

// --- Connections ---

// conn_err returns the reason c is not usable.
static so_error* conn_err(const net_unix_conn* c) {
    return c->closed ? &net_err_closed : &net_err_invalid;
}

so_error* net_dial_unix(so_string path, net_unix_conn* c) {
    *c = (net_unix_conn){0};
    char buf[net_max_unix_path_len + 1];
    so_error* err = copy_path(path, buf);
    if (err != NULL) return err;
    intptr_t s;
    err = net__sys_socket(net__unix, false, &s);
    if (err != NULL) return err;
    // A Unix connect completes or fails at once on POSIX systems, but
    // waiting costs nothing where it doesn't.
    err = net__connect(s, net__sys_connect_unix(s, buf), (time_time){0});
    if (err != NULL) {
        net__sys_close(s);
        return err;
    }
    *c = (net_unix_conn){.sock = s, .open = true};
    memcpy(c->path, buf, sizeof buf);
    return NULL;
}

so_error* net_unix_conn_read(net_unix_conn* c, so_bytes p, so_int* n) {
    so_int m = 0;
    if (n == NULL) n = &m;
    *n = 0;
    if (!c->open) return conn_err(c);
    return net__read(c->sock, p, n, c->rdeadline);
}

so_error* net_unix_conn_write(net_unix_conn* c, so_bytes p, so_int* n) {
    so_int m = 0;
    if (n == NULL) n = &m;
    *n = 0;
    if (!c->open) return conn_err(c);
    return net__write(c->sock, p, n, c->wdeadline);
}

so_error* net_unix_conn_close(net_unix_conn* c) {
    if (!c->open) return conn_err(c);
    // The socket is released whatever close returns.
    c->open = false;
    c->closed = true;
    return net__sys_close(c->sock);
}

so_error* net_unix_conn_set_deadline(net_unix_conn* c, time_time t) {
    if (!c->open) return conn_err(c);
    c->rdeadline = t;
    c->wdeadline = t;
    return NULL;
}

so_error* net_unix_conn_set_read_deadline(net_unix_conn* c, time_time t) {
    if (!c->open) return conn_err(c);
    c->rdeadline = t;
    return NULL;
}

so_error* net_unix_conn_set_write_deadline(net_unix_conn* c, time_time t) {
    if (!c->open) return conn_err(c);
    c->wdeadline = t;
    return NULL;
}

so_string net_unix_conn_local_addr(const net_unix_conn* c) {
    return c->accepted ? so_make_string(c->path) : (so_string){0};
}

so_string net_unix_conn_remote_addr(const net_unix_conn* c) {
    return c->accepted ? (so_string){0} : so_make_string(c->path);
}

static so_error* conn_read(void* self, so_bytes p, so_int* n) {
    return net_unix_conn_read(self, p, n);
}

static so_error* conn_write(void* self, so_bytes p, so_int* n) {
    return net_unix_conn_write(self, p, n);
}

io_reader net_unix_conn_as_reader(net_unix_conn* c) {
    return (io_reader){.self = c, .read = conn_read};
}

io_writer net_unix_conn_as_writer(net_unix_conn* c) {
    return (io_writer){.self = c, .write = conn_write};
}

// --- Listeners ---

// listener_err returns the reason l is not usable.
static so_error* listener_err(const net_unix_listener* l) {
    return l->closed ? &net_err_closed : &net_err_invalid;
}

so_error* net_listen_unix(so_string path, net_unix_listener* l) {
    *l = (net_unix_listener){0};
    char buf[net_max_unix_path_len + 1];
    so_error* err = copy_path(path, buf);
    if (err != NULL) return err;
    intptr_t s;
    err = net__sys_socket(net__unix, false, &s);
    if (err != NULL) return err;
    err = net__sys_bind_unix(s, buf);
    if (err == NULL) {
        err = net__sys_listen(s);
        // The socket file exists once bound.
        if (err != NULL) net__sys_unlink(buf);
    }
    if (err != NULL) {
        net__sys_close(s);
        return err;
    }
    *l = (net_unix_listener){.sock = s, .open = true};
    memcpy(l->path, buf, sizeof buf);
    return NULL;
}

so_error* net_unix_listener_accept(net_unix_listener* l, net_unix_conn* c) {
    *c = (net_unix_conn){0};
    if (!l->open) return listener_err(l);
    intptr_t s;
    netip_addr_port raddr;  // unused: the peer is unnamed
    so_error* err = net__accept(l->sock, l->deadline, &s, &raddr);
    if (err != NULL) return err;
    *c = (net_unix_conn){.sock = s, .accepted = true, .open = true};
    memcpy(c->path, l->path, sizeof l->path);
    return NULL;
}

so_error* net_unix_listener_close(net_unix_listener* l) {
    if (!l->open) return listener_err(l);
    l->open = false;
    l->closed = true;
    so_error* err = net__sys_close(l->sock);
    net__sys_unlink(l->path);
    return err;
}

so_error* net_unix_listener_set_deadline(net_unix_listener* l, time_time t) {
    if (!l->open) return listener_err(l);
    l->deadline = t;
    return NULL;
}

so_string net_unix_listener_addr(const net_unix_listener* l) {
    return so_make_string(l->path);
}

#endif  // __STDC_HOSTED__
