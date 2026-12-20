// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#if __STDC_HOSTED__

#include "so/net/net.h"
#include "so/net/sys.h"

// --- Connections ---

// conn_err returns the reason c is not usable for I/O.
static so_error* conn_err(const net_tcp_conn* c) {
    return c->closed ? &net_err_closed : &net_err_invalid;
}

so_error* net_dial_tcp(netip_addr_port raddr, net_tcp_conn* c) {
    return net_dial_tcp_timeout(raddr, 0, c);
}

so_error* net_dial_tcp_timeout(netip_addr_port raddr, time_duration timeout, net_tcp_conn* c) {
    *c = (net_tcp_conn){0};
    if (!netip_addr_is_valid(raddr.addr)) return &net_err_invalid;
    time_time deadline = {0};
    if (timeout > 0) deadline = time_time_add(time_now(), timeout);
    intptr_t s;
    so_error* err = net__sys_socket(netip_addr_is6(raddr.addr) ? net__inet6 : net__inet4, false, &s);
    if (err != NULL) return err;
    err = net__connect(s, net__sys_connect(s, raddr), deadline);
    if (err != NULL) {
        net__sys_close(s);
        return err;
    }
    *c = (net_tcp_conn){.sock = s, .laddr = net__sys_sockname(s), .raddr = raddr, .open = true};
    return NULL;
}

so_error* net_tcp_conn_read(net_tcp_conn* c, so_bytes p, so_int* n) {
    so_int m = 0;
    if (n == NULL) n = &m;
    *n = 0;
    if (!c->open) return conn_err(c);
    return net__read(c->sock, p, n, c->rdeadline);
}

so_error* net_tcp_conn_write(net_tcp_conn* c, so_bytes p, so_int* n) {
    so_int m = 0;
    if (n == NULL) n = &m;
    *n = 0;
    if (!c->open) return conn_err(c);
    return net__write(c->sock, p, n, c->wdeadline);
}

so_error* net_tcp_conn_close(net_tcp_conn* c) {
    if (!c->open) return conn_err(c);
    // The socket is released whatever close returns.
    c->open = false;
    c->closed = true;
    return net__sys_close(c->sock);
}

so_error* net_tcp_conn_set_deadline(net_tcp_conn* c, time_time t) {
    if (!c->open) return conn_err(c);
    c->rdeadline = t;
    c->wdeadline = t;
    return NULL;
}

so_error* net_tcp_conn_set_read_deadline(net_tcp_conn* c, time_time t) {
    if (!c->open) return conn_err(c);
    c->rdeadline = t;
    return NULL;
}

so_error* net_tcp_conn_set_write_deadline(net_tcp_conn* c, time_time t) {
    if (!c->open) return conn_err(c);
    c->wdeadline = t;
    return NULL;
}

netip_addr_port net_tcp_conn_local_addr(const net_tcp_conn* c) {
    return c->laddr;
}

netip_addr_port net_tcp_conn_remote_addr(const net_tcp_conn* c) {
    return c->raddr;
}

static so_error* conn_read(void* self, so_bytes p, so_int* n) {
    return net_tcp_conn_read(self, p, n);
}

static so_error* conn_write(void* self, so_bytes p, so_int* n) {
    return net_tcp_conn_write(self, p, n);
}

io_reader net_tcp_conn_as_reader(net_tcp_conn* c) {
    return (io_reader){.self = c, .read = conn_read};
}

io_writer net_tcp_conn_as_writer(net_tcp_conn* c) {
    return (io_writer){.self = c, .write = conn_write};
}

// --- Listeners ---

// listener_err returns the reason l is not usable.
static so_error* listener_err(const net_tcp_listener* l) {
    return l->closed ? &net_err_closed : &net_err_invalid;
}

so_error* net_listen_tcp(netip_addr_port laddr, net_tcp_listener* l) {
    *l = (net_tcp_listener){0};
    if (!netip_addr_is_valid(laddr.addr)) laddr.addr = netip_ipv4_unspecified();
    intptr_t s;
    so_error* err = net__sys_socket(netip_addr_is6(laddr.addr) ? net__inet6 : net__inet4, false, &s);
    if (err != NULL) return err;
    err = net__sys_bind(s, laddr);
    if (err == NULL) err = net__sys_listen(s);
    if (err != NULL) {
        net__sys_close(s);
        return err;
    }
    // With port 0, the system has chosen the port.
    *l = (net_tcp_listener){.sock = s, .addr = net__sys_sockname(s), .open = true};
    return NULL;
}

so_error* net_tcp_listener_accept(net_tcp_listener* l, net_tcp_conn* c) {
    *c = (net_tcp_conn){0};
    if (!l->open) return listener_err(l);
    intptr_t s;
    netip_addr_port raddr;
    so_error* err = net__accept(l->sock, l->deadline, &s, &raddr);
    if (err != NULL) return err;
    *c = (net_tcp_conn){.sock = s, .laddr = net__sys_sockname(s), .raddr = raddr, .open = true};
    return NULL;
}

so_error* net_tcp_listener_close(net_tcp_listener* l) {
    if (!l->open) return listener_err(l);
    l->open = false;
    l->closed = true;
    return net__sys_close(l->sock);
}

so_error* net_tcp_listener_set_deadline(net_tcp_listener* l, time_time t) {
    if (!l->open) return listener_err(l);
    l->deadline = t;
    return NULL;
}

netip_addr_port net_tcp_listener_addr(const net_tcp_listener* l) {
    return l->addr;
}

#endif  // __STDC_HOSTED__
