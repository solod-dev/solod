// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#if __STDC_HOSTED__

#include "so/net/net.h"
#include "so/net/sys.h"

// conn_err returns the reason c is not usable.
static so_error* conn_err(const net_udp_conn* c) {
    return c->closed ? &net_err_closed : &net_err_invalid;
}

// open_socket creates a UDP socket of addr's family and binds it to addr,
// or connects it to addr if connect is true.
static so_error* open_socket(netip_addr_port addr, bool connect, net_udp_conn* c) {
    intptr_t s;
    so_error* err = net__sys_socket(netip_addr_is6(addr.addr) ? net__inet6 : net__inet4, true, &s);
    if (err != NULL) return err;
    // A UDP connect only records the peer, so it never blocks.
    err = connect ? net__sys_connect(s, addr) : net__sys_bind(s, addr);
    if (err != NULL) {
        net__sys_close(s);
        return err;
    }
    *c = (net_udp_conn){.sock = s, .laddr = net__sys_sockname(s), .open = true};
    if (connect) {
        c->raddr = addr;
        c->connected = true;
    }
    return NULL;
}

so_error* net_dial_udp(netip_addr_port raddr, net_udp_conn* c) {
    *c = (net_udp_conn){0};
    if (!netip_addr_is_valid(raddr.addr)) return &net_err_invalid;
    return open_socket(raddr, true, c);
}

so_error* net_listen_udp(netip_addr_port laddr, net_udp_conn* c) {
    *c = (net_udp_conn){0};
    if (!netip_addr_is_valid(laddr.addr)) laddr.addr = netip_ipv4_unspecified();
    return open_socket(laddr, false, c);
}

so_error* net_udp_conn_read(net_udp_conn* c, so_bytes p, so_int* n) {
    return net_udp_conn_read_from(c, p, n, NULL);
}

so_error* net_udp_conn_read_from(net_udp_conn* c, so_bytes p, so_int* n, netip_addr_port* addr) {
    so_int m = 0;
    if (n == NULL) n = &m;
    *n = 0;
    if (addr != NULL) *addr = (netip_addr_port){0};
    if (!c->open) return conn_err(c);
    // Receiving into an empty buffer would discard a datagram.
    if (p.len == 0) return NULL;
    so_int len = p.len < net__max_rw ? p.len : net__max_rw;
    for (;;) {
        if (net__expired(c->rdeadline)) return &net_err_timeout;
        so_error* err = net__sys_recv_from(c->sock, p.data, len, n, addr);
        if (err != &net__err_would_block) return err;
        err = net__wait(c->sock, false, c->rdeadline);
        if (err != NULL && err != &net__err_would_block) return err;
    }
}

// send_datagram sends p as one datagram from c, to addr if to is true.
static so_error* send_datagram(net_udp_conn* c, so_bytes p, bool to, netip_addr_port addr, so_int* n) {
    so_int m = 0;
    if (n == NULL) n = &m;
    *n = 0;
    if (p.len > net__max_rw) return &net_err_msg_too_long;
    for (;;) {
        if (net__expired(c->wdeadline)) return &net_err_timeout;
        so_error* err = to ? net__sys_send_to(c->sock, p.data, p.len, addr, n) : net__sys_send(c->sock, p.data, p.len, n);
        if (err != &net__err_would_block) return err;
        err = net__wait(c->sock, true, c->wdeadline);
        if (err != NULL && err != &net__err_would_block) return err;
    }
}

so_error* net_udp_conn_write(net_udp_conn* c, so_bytes p, so_int* n) {
    if (n != NULL) *n = 0;
    if (!c->open) return conn_err(c);
    if (!c->connected) return &net_err_invalid;
    return send_datagram(c, p, false, (netip_addr_port){0}, n);
}

so_error* net_udp_conn_write_to(net_udp_conn* c, so_bytes p, netip_addr_port addr, so_int* n) {
    if (n != NULL) *n = 0;
    if (!c->open) return conn_err(c);
    if (c->connected || !netip_addr_is_valid(addr.addr)) return &net_err_invalid;
    // An IPv4 socket can't send to IPv6, nor the other way round.
    if (netip_addr_is6(addr.addr) != netip_addr_is6(c->laddr.addr)) return &net_err_addr_not_avail;
    return send_datagram(c, p, true, addr, n);
}

so_error* net_udp_conn_close(net_udp_conn* c) {
    if (!c->open) return conn_err(c);
    // The socket is released whatever close returns.
    c->open = false;
    c->closed = true;
    return net__sys_close(c->sock);
}

so_error* net_udp_conn_set_deadline(net_udp_conn* c, time_time t) {
    if (!c->open) return conn_err(c);
    c->rdeadline = t;
    c->wdeadline = t;
    return NULL;
}

so_error* net_udp_conn_set_read_deadline(net_udp_conn* c, time_time t) {
    if (!c->open) return conn_err(c);
    c->rdeadline = t;
    return NULL;
}

so_error* net_udp_conn_set_write_deadline(net_udp_conn* c, time_time t) {
    if (!c->open) return conn_err(c);
    c->wdeadline = t;
    return NULL;
}

netip_addr_port net_udp_conn_local_addr(const net_udp_conn* c) {
    return c->laddr;
}

netip_addr_port net_udp_conn_remote_addr(const net_udp_conn* c) {
    return c->raddr;
}

#endif  // __STDC_HOSTED__
