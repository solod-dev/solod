// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#if __STDC_HOSTED__

#include "so/net/net.h"
#include "so/net/sys.h"

#include <string.h>

// max_name is the longest host or service name looked up: a DNS name has
// at most 253 characters.
enum { max_name = 255 };

// max_dial is the most addresses net_dial_tcp_host tries.
enum { max_dial = 8 };

// copy_name copies s into buf as a NUL-terminated string, reporting
// false if s is too long or contains a NUL byte.
static bool copy_name(char buf[max_name + 1], so_string s) {
    if (s.len > max_name || memchr(s.data, 0, (size_t)s.len) != NULL) return false;
    memcpy(buf, s.data, (size_t)s.len);
    buf[s.len] = 0;
    return true;
}

so_error* net_lookup_host(netip_addrs addrs, so_string host, so_int* n) {
    so_int m = 0;
    if (n == NULL) n = &m;
    *n = 0;
    if (addrs.len == 0) return &net_err_invalid;
    netip_addr ip;
    if (netip_parse_addr(host, &ip) == NULL) {
        addrs.data[0] = ip;
        *n = 1;
        return NULL;
    }
    // The resolver would accept a zone and drop it, but netip_addr has no
    // zones.
    char name[max_name + 1];
    if (host.len == 0 || memchr(host.data, '%', (size_t)host.len) != NULL || !copy_name(name, host)) {
        return &net_err_no_such_host;
    }
    return net__sys_lookup_host(addrs, name, n);
}

so_error* net_lookup_port(so_string service, uint16_t* port) {
    *port = 0;
    so_int i = 0;
    uint32_t v = 0;
    for (; i < service.len && service.data[i] >= '0' && service.data[i] <= '9'; i++) {
        v = v * 10 + (uint32_t)(service.data[i] - '0');
        if (v > 65535) return &net_err_invalid_port;
    }
    if (i == service.len) {
        *port = (uint16_t)v;
        return NULL;
    }
    char name[max_name + 1];
    if (!copy_name(name, service)) return &net_err_invalid_port;
    return net__sys_lookup_port(name, port);
}

// split_lookup splits address into host and port and looks up the port.
static so_error* split_lookup(so_string address, so_string* host, uint16_t* port) {
    so_string service;
    so_error* err = net_split_host_port(address, host, &service);
    if (err != NULL) return err;
    return net_lookup_port(service, port);
}

so_error* net_resolve_addr_port(so_string address, netip_addr_port* ap) {
    *ap = (netip_addr_port){0};
    so_string host;
    uint16_t port;
    so_error* err = split_lookup(address, &host, &port);
    if (err != NULL) return err;
    netip_addr ip = netip_ipv4_unspecified();
    if (host.len > 0) {
        err = net_lookup_host((netip_addrs){&ip, 1, 1}, host, NULL);
        if (err != NULL) return err;
    }
    *ap = (netip_addr_port){ip, port};
    return NULL;
}

so_error* net_dial_tcp_host(so_string address, time_duration timeout, net_tcp_conn* c) {
    *c = (net_tcp_conn){0};
    so_string host;
    uint16_t port;
    so_error* err = split_lookup(address, &host, &port);
    if (err != NULL) return err;
    netip_addr ips[max_dial];
    so_int n;
    err = net_lookup_host(so_make_slice(netip_addrs, ips), host, &n);
    if (err != NULL) return err;

    time_time deadline = {0};
    if (timeout > 0) deadline = time_time_add(time_now(), timeout);
    // The first error is the most telling: a later address is often one
    // the system cannot reach at all, as Go notes.
    so_error* first = NULL;
    for (so_int i = 0; i < n; i++) {
        time_duration left = 0;
        if (timeout > 0) {
            left = time_until(deadline);
            if (left <= 0) return first != NULL ? first : &net_err_timeout;
        }
        err = net_dial_tcp_timeout((netip_addr_port){ips[i], port}, left, c);
        if (err == NULL) return NULL;
        if (first == NULL) first = err;
    }
    return first;
}

#endif  // __STDC_HOSTED__
