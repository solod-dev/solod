// System calls: the platform layer of package net, defined in
// sys_posix.c and sys_windows.c. Internal to the package.
//
// The functions return NULL on success and a net error on failure. They
// retry calls interrupted by a signal.
#pragma once

#include "so/net/net.h"

// net__sys_tcp_socket creates a TCP socket for IPv6 if v6 is true, or for
// IPv4 otherwise. Child processes don't inherit it, and writing to it
// after the peer has closed never raises SIGPIPE.
so_error* net__sys_tcp_socket(bool v6, intptr_t* s);
so_error* net__sys_bind(intptr_t s, netip_addr_port addr);
so_error* net__sys_listen(intptr_t s);
so_error* net__sys_connect(intptr_t s, netip_addr_port addr);

// net__sys_accept accepts a connection on s, storing the new socket in c
// and the peer's address in raddr.
so_error* net__sys_accept(intptr_t s, intptr_t* c, netip_addr_port* raddr);

// net__sys_recv reads up to len bytes into buf; 0 bytes means end of stream.
so_error* net__sys_recv(intptr_t s, so_byte* buf, so_int len, so_int* n);

// net__sys_send writes up to len bytes from buf.
so_error* net__sys_send(intptr_t s, const so_byte* buf, so_int len, so_int* n);
so_error* net__sys_close(intptr_t s);

// net__sys_sockname returns the local address of s, or the zero value on
// failure.
netip_addr_port net__sys_sockname(intptr_t s);
