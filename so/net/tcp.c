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

// connect_until connects s to raddr, giving up after the deadline t (if set).
static so_error* connect_until(intptr_t s, netip_addr_port raddr, time_time t) {
    so_error* err = net__sys_connect(s, raddr);
    while (err == &net__err_would_block) {
        if (net__expired(t)) return &net_err_timeout;
        err = net__wait(s, true, t);
        if (err == NULL) err = net__sys_connect_result(s);
    }
    return err;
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
    so_error* err = net__sys_socket(netip_addr_is6(raddr.addr), false, &s);
    if (err != NULL) return err;
    err = connect_until(s, raddr, deadline);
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
    so_int len = p.len < net__max_rw ? p.len : net__max_rw;
    for (;;) {
        // An expired deadline fails even if data is waiting, as in Go.
        if (net__expired(c->rdeadline)) return &net_err_timeout;
        so_error* err = net__sys_recv(c->sock, p.data, len, n);
        if (err == NULL) return *n == 0 ? &io_eof : NULL;
        if (err != &net__err_would_block) return err;
        err = net__wait(c->sock, false, c->rdeadline);
        if (err != NULL && err != &net__err_would_block) return err;
    }
}

so_error* net_tcp_conn_write(net_tcp_conn* c, so_bytes p, so_int* n) {
    so_int m = 0;
    if (n == NULL) n = &m;
    *n = 0;
    if (!c->open) return conn_err(c);
    // A send may write fewer bytes than asked when the socket's send
    // buffer fills up, so keep writing until all of p is written.
    while (*n < p.len) {
        if (net__expired(c->wdeadline)) return &net_err_timeout;
        so_int len = p.len - *n < net__max_rw ? p.len - *n : net__max_rw;
        so_int nw = 0;
        so_error* err = net__sys_send(c->sock, p.data + *n, len, &nw);
        if (err == &net__err_would_block) {
            err = net__wait(c->sock, true, c->wdeadline);
            if (err != NULL && err != &net__err_would_block) return err;
            continue;
        }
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
    so_error* err = net__sys_socket(netip_addr_is6(laddr.addr), false, &s);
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
    for (;;) {
        if (net__expired(l->deadline)) return &net_err_timeout;
        so_error* err = net__sys_accept(l->sock, &s, &raddr);
        if (err == NULL) break;
        if (err != &net__err_would_block) return err;
        err = net__wait(l->sock, false, l->deadline);
        if (err != NULL && err != &net__err_would_block) return err;
    }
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
