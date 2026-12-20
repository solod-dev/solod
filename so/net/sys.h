// System calls: the platform layer of package net, defined in
// sys_posix.c and sys_windows.c. Internal to the package.
//
// Sockets are non-blocking. The functions return NULL on success and a
// net error on failure; a call that would block returns
// net__err_would_block, and the caller waits with net__sys_wait.
#pragma once

#include "so/net/net.h"

// net__err_would_block reports that a call on a non-blocking socket
// would block. It never leaves the package.
extern so_error net__err_would_block;

// net__max_rw is the most bytes one read or write system call transfers.
enum { net__max_rw = 1 << 30 };

// net__expired reports whether the deadline t is set and has passed.
bool net__expired(time_time t);

// net__wait waits until s is ready for reading, or for writing if write
// is true, but not past the deadline t (if set). It returns NULL when s
// is ready and net__err_would_block when t has passed.
so_error* net__wait(intptr_t s, bool write, time_time t);

// net__sys_socket creates a non-blocking socket, UDP if udp is true and
// TCP otherwise, for IPv6 if v6 is true and IPv4 otherwise. Child
// processes don't inherit it, and writing to it after the peer has closed
// never raises SIGPIPE.
so_error* net__sys_socket(bool v6, bool udp, intptr_t* s);
so_error* net__sys_bind(intptr_t s, netip_addr_port addr);
so_error* net__sys_listen(intptr_t s);

// net__sys_connect starts connecting s to addr. If the connection is not
// complete yet, it returns net__err_would_block: wait until s is writable,
// then get the result with net__sys_connect_result.
so_error* net__sys_connect(intptr_t s, netip_addr_port addr);
so_error* net__sys_connect_result(intptr_t s);

// net__sys_accept accepts a connection on s, storing the new socket, made
// like those of net__sys_socket, in c and the peer's address in raddr.
so_error* net__sys_accept(intptr_t s, intptr_t* c, netip_addr_port* raddr);

// net__sys_recv reads up to len bytes into buf; 0 bytes means end of stream.
so_error* net__sys_recv(intptr_t s, so_byte* buf, so_int len, so_int* n);

// net__sys_send writes up to len bytes from buf.
so_error* net__sys_send(intptr_t s, const so_byte* buf, so_int len, so_int* n);

// net__sys_recv_from reads one datagram into buf, storing its length in n
// and its source in addr (unless addr is NULL). A datagram longer than
// len is cut to len bytes and reported as net_err_msg_too_long.
so_error* net__sys_recv_from(intptr_t s, so_byte* buf, so_int len, so_int* n, netip_addr_port* addr);

// net__sys_send_to sends len bytes from buf as one datagram to addr.
so_error* net__sys_send_to(intptr_t s, const so_byte* buf, so_int len, netip_addr_port addr, so_int* n);
so_error* net__sys_close(intptr_t s);

// net__sys_wait waits until s is ready for reading (or accepting), or for
// writing if write is true, but no longer than ms milliseconds; a
// negative ms means no limit. It returns NULL when s is ready, which
// includes a failed connect or a reset, and net__err_would_block when the
// time is up.
so_error* net__sys_wait(intptr_t s, bool write, int ms);

// net__sys_lookup_host resolves host, a NUL-terminated host name, as
// net_lookup_host does.
so_error* net__sys_lookup_host(netip_addrs addrs, const char* host, so_int* n);

// net__sys_lookup_port looks up the NUL-terminated service name in the
// services database, for any protocol. It returns net_err_invalid_port if
// the name is unknown.
so_error* net__sys_lookup_port(const char* name, uint16_t* port);

// net__sys_sockname returns the local address of s, or the zero value on
// failure.
netip_addr_port net__sys_sockname(intptr_t s);
