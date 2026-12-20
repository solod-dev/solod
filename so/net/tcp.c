// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#if __STDC_HOSTED__

#include "so/net/net.h"
#include "so/net/sys.h"

// max_rw is the most bytes one read or write system call transfers.
enum { max_rw = 1 << 30 };

// --- Connections ---

// conn_err returns the reason c is not usable for I/O.
static so_error* conn_err(const net_tcp_conn* c) {
    return c->closed ? &net_err_closed : &net_err_invalid;
}

so_error* net_dial_tcp(netip_addr_port raddr, net_tcp_conn* c) {
    *c = (net_tcp_conn){0};
    if (!netip_addr_is_valid(raddr.addr)) return &net_err_invalid;
    intptr_t s;
    so_error* err = net__sys_tcp_socket(netip_addr_is6(raddr.addr), &s);
    if (err != NULL) return err;
    // A blocking connect interrupted by a signal keeps connecting in the
    // background, so it is not retried; see net__sys_connect.
    err = net__sys_connect(s, raddr);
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
    if (p.len == 0) return NULL;
    so_int len = p.len < max_rw ? p.len : max_rw;
    so_error* err = net__sys_recv(c->sock, p.data, len, n);
    if (err != NULL) return err;
    if (*n == 0) return &io_eof;
    return NULL;
}

so_error* net_tcp_conn_write(net_tcp_conn* c, so_bytes p, so_int* n) {
    so_int m = 0;
    if (n == NULL) n = &m;
    *n = 0;
    if (!c->open) return conn_err(c);
    // A send may write fewer bytes than asked when the socket's send
    // buffer fills up, so keep writing until all of p is written.
    while (*n < p.len) {
        so_int len = p.len - *n < max_rw ? p.len - *n : max_rw;
        so_int nw = 0;
        so_error* err = net__sys_send(c->sock, p.data + *n, len, &nw);
        if (err != NULL) return err;
        if (nw == 0) return &io_err_short_write;
        *n += nw;
    }
    return NULL;
}

so_error* net_tcp_conn_close(net_tcp_conn* c) {
    if (!c->open) return conn_err(c);
    // The socket is released whatever close returns.
    c->open = false;
    c->closed = true;
    return net__sys_close(c->sock);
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
    so_error* err = net__sys_tcp_socket(netip_addr_is6(laddr.addr), &s);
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
    so_error* err = net__sys_accept(l->sock, &s, &raddr);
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

netip_addr_port net_tcp_listener_addr(const net_tcp_listener* l) {
    return l->addr;
}

#endif  // __STDC_HOSTED__
