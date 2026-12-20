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

// net__read reads from the stream socket s into p as net_tcp_conn_read
// does, giving up after the deadline t (if set).
so_error* net__read(intptr_t s, so_bytes p, so_int* n, time_time t);

// net__write writes p to the stream socket s as net_tcp_conn_write does,
// giving up after the deadline t (if set).
so_error* net__write(intptr_t s, so_bytes p, so_int* n, time_time t);

// net__accept accepts a connection on the listening socket s as
// net__sys_accept does, giving up after the deadline t (if set).
so_error* net__accept(intptr_t s, time_time t, intptr_t* c, netip_addr_port* raddr);

// net__connect finishes connecting s, given err, the result of starting
// the connect: it waits while the connect is in progress, giving up after
// the deadline t (if set).
so_error* net__connect(intptr_t s, so_error* err, time_time t);

// net__family is the address family of a socket.
typedef enum net__family {
    net__inet4,
    net__inet6,
    net__unix,
} net__family;

// net__sys_socket creates a non-blocking socket of family f, datagram if
// udp is true and stream otherwise. Child processes don't inherit it, and
// writing to it after the peer has closed never raises SIGPIPE.
so_error* net__sys_socket(net__family f, bool udp, intptr_t* s);
so_error* net__sys_bind(intptr_t s, netip_addr_port addr);

// net__sys_bind_unix binds s to the NUL-terminated socket path, which
// creates the socket file.
so_error* net__sys_bind_unix(intptr_t s, const char* path);
so_error* net__sys_listen(intptr_t s);

// net__sys_connect starts connecting s to addr. If the connection is not
// complete yet, it returns net__err_would_block: wait until s is writable,
// then get the result with net__sys_connect_result.
so_error* net__sys_connect(intptr_t s, netip_addr_port addr);
so_error* net__sys_connect_result(intptr_t s);

// net__sys_connect_unix starts connecting s to the NUL-terminated socket
// path, as net__sys_connect does.
so_error* net__sys_connect_unix(intptr_t s, const char* path);

// net__sys_accept accepts a connection on s, storing the new socket, made
// like those of net__sys_socket, in c and the peer's address in raddr
// (the zero value for a Unix socket).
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

// net__sys_unlink removes the file at the NUL-terminated path.
so_error* net__sys_unlink(const char* path);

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
