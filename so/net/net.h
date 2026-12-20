// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Package net provides basic networking. Ported from Go's net.
//
// It needs a hosted environment (POSIX or Windows). TCP and UDP addresses
// are netip_addr_port values; Unix socket addresses are file paths.
//
// Connections are unbuffered: each read or write is a system call. Wrap
// a connection in a bufio reader or writer for many small reads or writes.
#pragma once

#include "so/builtin/builtin.h"
#include "so/io/io.h"
#include "so/netip/netip.h"
#include "so/time/time.h"

#if !__STDC_HOSTED__
#error "net: hosted environment required"
#endif

// --- Errors ---

// net_err_missing_port reports an address without a port.
extern so_error net_err_missing_port;

// net_err_missing_bracket reports an IPv6 literal without its closing ']'.
extern so_error net_err_missing_bracket;

// net_err_too_many_colons reports an unbracketed address with more than
// one colon.
extern so_error net_err_too_many_colons;

// net_err_unexpected_bracket reports a '[' or ']' out of place. Go
// reports the two brackets with separate messages.
extern so_error net_err_unexpected_bracket;

// net_err_invalid is returned by functions on a connection or listener
// that was never opened.
extern so_error net_err_invalid;

// net_err_closed is returned by functions on a closed connection or
// listener.
extern so_error net_err_closed;

// net_err_addr_in_use reports that the local address is already in use.
extern so_error net_err_addr_in_use;

// net_err_addr_not_avail reports that the address is not available on
// this machine.
extern so_error net_err_addr_not_avail;

// net_err_conn_refused reports that the remote host refused the connection.
extern so_error net_err_conn_refused;

// net_err_conn_reset reports that the peer reset the connection.
extern so_error net_err_conn_reset;

// net_err_conn_aborted reports that the connection was aborted locally.
extern so_error net_err_conn_aborted;

// net_err_broken_pipe reports a write to a connection whose peer has
// closed it.
extern so_error net_err_broken_pipe;

// net_err_unreachable reports that the network or host is unreachable.
extern so_error net_err_unreachable;

// net_err_timeout reports that a deadline or timeout has passed.
extern so_error net_err_timeout;

// net_err_msg_too_long reports a datagram too long for the buffer it is
// read into, or too long to send.
extern so_error net_err_msg_too_long;

// net_err_no_such_host reports a host name that does not resolve.
extern so_error net_err_no_such_host;

// net_err_invalid_port reports a port that is neither a number from 0 to
// 65535 nor a known service name.
extern so_error net_err_invalid_port;

// net_err_not_exist reports that a Unix socket path, or a directory in
// it, does not exist.
extern so_error net_err_not_exist;

// net_err_permission reports that the system denied access, such as to a
// Unix socket path or a privileged port.
extern so_error net_err_permission;

// net_err_io reports any other network failure.
extern so_error net_err_io;

// --- Host and port ---

// net_split_host_port splits a network address of the form "host:port",
// "host%zone:port", "[host]:port" or "[host%zone]:port" into host (or
// host%zone) and port, which are views into hostport. On failure, it
// stores empty strings and returns one of the errors above.
//
// A literal IPv6 address in hostport must be enclosed in square brackets,
// as in "[::1]:80". Neither host nor port is validated: "a b:c" splits
// into "a b" and "c".
so_error* net_split_host_port(so_string hostport, so_string* host, so_string* port);

// net_join_host_port combines host and port into a network address of
// the form "host:port", or "[host]:port" if host contains a colon, as a
// literal IPv6 address does. It writes the result to the start of buf and
// returns a view of it. buf needs at most host.len+port.len+3 bytes.
so_string net_join_host_port(so_bytes buf, so_string host, so_string port);

// --- Name resolution ---
//
// Lookups use the system resolver, so /etc/hosts and other local sources
// apply. They block until the resolver answers; deadlines or timeouts
// do not apply.

// net_lookup_host resolves host, a host name or an IP literal, storing up
// to addrs.len of its addresses in addrs, in the order the system prefers,
// and their number in n (unless n is NULL). An IP literal resolves to
// itself. It returns net_err_no_such_host if host doesn't resolve,
// including an empty host or one with an IPv6 zone ("fe80::1%eth0"),
// and net_err_invalid if addrs is empty.
so_error* net_lookup_host(netip_addrs addrs, so_string host, so_int* n);

// net_lookup_port stores in port the port of service: a decimal number
// from 0 to 65535, or a name from the services database, such as "http".
// An empty service means port 0. It returns net_err_invalid_port for
// anything else.
//
// Looking up a name is not thread-safe on POSIX systems, where the
// services database returns its result in static storage. A number is
// always safe.
so_error* net_lookup_port(so_string service, uint16_t* port);

// net_resolve_addr_port resolves a network address of the form
// "host:port", as described by net_split_host_port, to the first address
// of host and the port, and stores it in ap. An empty host gives 0.0.0.0,
// which listens on all IPv4 interfaces.
so_error* net_resolve_addr_port(so_string address, netip_addr_port* ap);

// --- TCP ---

// net_tcp_conn is a TCP connection. The zero net_tcp_conn is not open:
// its functions return net_err_invalid. After net_tcp_conn_close, they
// return net_err_closed. Don't copy a connection once it is open.
typedef struct net_tcp_conn {
    intptr_t sock;  // file descriptor on POSIX, SOCKET on Windows
    netip_addr_port laddr, raddr;
    time_time rdeadline, wdeadline;  // zero means none
    bool open;
    bool closed;
} net_tcp_conn;

// net_dial_tcp connects to raddr and stores the connection in c. The
// system chooses the local address. raddr needs a valid address, IPv4 or
// IPv6; otherwise net_dial_tcp returns net_err_invalid.
so_error* net_dial_tcp(netip_addr_port raddr, net_tcp_conn* c);

// net_dial_tcp_timeout is like net_dial_tcp, but gives up with
// net_err_timeout if the connection takes longer than timeout. A timeout
// of zero or less means no timeout.
so_error* net_dial_tcp_timeout(netip_addr_port raddr, time_duration timeout, net_tcp_conn* c);

// net_dial_tcp_host connects to address, of the form "host:port", and
// stores the connection in c. It tries each address of host in turn, up to
// 8 of them, until one connects, and returns the first error if none does.
// A positive timeout bounds all the attempts, but not the lookup of host.
so_error* net_dial_tcp_host(so_string address, time_duration timeout, net_tcp_conn* c);

// net_tcp_conn_read reads up to p.len bytes from c into p. It stores the
// number of bytes read in n (if not NULL) and returns any error
// encountered. When the peer has closed the connection, it returns io_eof
// with n == 0.
so_error* net_tcp_conn_read(net_tcp_conn* c, so_bytes p, so_int* n);

// net_tcp_conn_write writes p.len bytes from p to c. It stores the number
// of bytes written in n (if not NULL) and returns an error if n < p.len.
so_error* net_tcp_conn_write(net_tcp_conn* c, so_bytes p, so_int* n);

// net_tcp_conn_close closes the connection. It returns net_err_closed if
// it has already been called.
so_error* net_tcp_conn_close(net_tcp_conn* c);

// net_tcp_conn_set_deadline sets both the read and write deadlines of c.
//
// A deadline is an absolute time after which reads or writes fail with
// net_err_timeout instead of blocking. It applies to all later calls, not
// just the next one, and the connection stays usable: set a later
// deadline to go on. A deadline in the past makes calls fail at once. The
// zero time_time means no deadline. Extending the deadline after each
// successful call gives an idle timeout.
//
// It returns net_err_invalid or net_err_closed if c is not open.
so_error* net_tcp_conn_set_deadline(net_tcp_conn* c, time_time t);

// net_tcp_conn_set_read_deadline sets the deadline for reads from c.
so_error* net_tcp_conn_set_read_deadline(net_tcp_conn* c, time_time t);

// net_tcp_conn_set_write_deadline sets the deadline for writes to c. A
// write that times out may have written some of its bytes, as n reports.
so_error* net_tcp_conn_set_write_deadline(net_tcp_conn* c, time_time t);

// net_tcp_conn_local_addr returns the local address of c.
netip_addr_port net_tcp_conn_local_addr(const net_tcp_conn* c);

// net_tcp_conn_remote_addr returns the remote address of c.
netip_addr_port net_tcp_conn_remote_addr(const net_tcp_conn* c);

// net_tcp_conn_as_reader returns c as an io_reader. c must outlive the
// reader.
io_reader net_tcp_conn_as_reader(net_tcp_conn* c);

// net_tcp_conn_as_writer returns c as an io_writer. c must outlive the
// writer.
io_writer net_tcp_conn_as_writer(net_tcp_conn* c);

// net_tcp_listener is a TCP listener. The zero net_tcp_listener is not
// open: its functions return net_err_invalid. After
// net_tcp_listener_close, they return net_err_closed.
typedef struct net_tcp_listener {
    intptr_t sock;  // file descriptor on POSIX, SOCKET on Windows
    netip_addr_port addr;
    time_time deadline;  // zero means none
    bool open;
    bool closed;
} net_tcp_listener;

// net_listen_tcp listens on the local address laddr and stores the
// listener in l. If laddr has no valid address, as the zero value does,
// it listens on all IPv4 interfaces (0.0.0.0); pass the IPv6 unspecified
// address (::) for all IPv6 interfaces. Port 0 lets the system choose a
// free port.
so_error* net_listen_tcp(netip_addr_port laddr, net_tcp_listener* l);

// net_tcp_listener_accept waits for the next connection to l and stores
// it in c.
so_error* net_tcp_listener_accept(net_tcp_listener* l, net_tcp_conn* c);

// net_tcp_listener_close stops listening. Connections already accepted
// stay open. It returns net_err_closed if it has already been called.
so_error* net_tcp_listener_close(net_tcp_listener* l);

// net_tcp_listener_set_deadline sets the deadline for accepting on l, as
// net_tcp_conn_set_deadline does for a connection. It returns
// net_err_invalid or net_err_closed if l is not open.
so_error* net_tcp_listener_set_deadline(net_tcp_listener* l, time_time t);

// net_tcp_listener_addr returns the local address of l.
netip_addr_port net_tcp_listener_addr(const net_tcp_listener* l);

// --- UDP ---

// net_udp_conn is a UDP socket. A connected one, from net_dial_udp,
// exchanges datagrams with one peer through net_udp_conn_read and
// net_udp_conn_write. An unconnected one, from net_listen_udp, exchanges
// them with any peer through net_udp_conn_read_from and
// net_udp_conn_write_to.
//
// The zero net_udp_conn is not open: its functions return
// net_err_invalid. After net_udp_conn_close, they return net_err_closed.
typedef struct net_udp_conn {
    intptr_t sock;
    netip_addr_port laddr, raddr;  // raddr is zero if not connected
    time_time rdeadline, wdeadline;
    bool connected;
    bool open;
    bool closed;
} net_udp_conn;

// net_dial_udp creates a UDP socket connected to raddr and stores it in c.
// The system picks the local address. Nothing is sent, so the call
// succeeds even if no one listens at raddr. raddr must be IPv4 or IPv6;
// otherwise net_dial_udp returns net_err_invalid.
so_error* net_dial_udp(netip_addr_port raddr, net_udp_conn* c);

// net_listen_udp creates an unconnected UDP socket bound to the local
// address laddr and stores it in c. The zero laddr.addr binds all IPv4
// interfaces (0.0.0.0), and port 0 lets the system pick a port, which
// net_udp_conn_local_addr reports.
so_error* net_listen_udp(netip_addr_port laddr, net_udp_conn* c);

// net_udp_conn_read reads one datagram from c into p and stores its length
// in n (unless n is NULL). An empty datagram reads as 0 bytes. If the
// datagram is longer than p, read fills p, discards the rest and returns
// net_err_msg_too_long. An empty p returns at once, reading nothing.
so_error* net_udp_conn_read(net_udp_conn* c, so_bytes p, so_int* n);

// net_udp_conn_read_from is like net_udp_conn_read, but also stores the
// datagram's source in addr (unless addr is NULL).
so_error* net_udp_conn_read_from(net_udp_conn* c, so_bytes p, so_int* n, netip_addr_port* addr);

// net_udp_conn_write sends p as one datagram to the peer of a connected
// c, and stores p.len in n (unless n is NULL). It returns net_err_invalid
// if c is not connected, and net_err_msg_too_long if p is too long for
// a datagram.
so_error* net_udp_conn_write(net_udp_conn* c, so_bytes p, so_int* n);

// net_udp_conn_write_to is like net_udp_conn_write, but sends to addr
// from an unconnected c. It returns net_err_invalid if c is connected or
// addr is not IPv4 or IPv6, and net_err_addr_not_avail if addr's family
// differs from c's local address.
so_error* net_udp_conn_write_to(net_udp_conn* c, so_bytes p, netip_addr_port addr, so_int* n);

// net_udp_conn_close closes c. It returns net_err_closed if c is already
// closed.
so_error* net_udp_conn_close(net_udp_conn* c);

// net_udp_conn_set_deadline sets both the read and write deadlines of c,
// as net_tcp_conn_set_deadline does for a TCP connection.
so_error* net_udp_conn_set_deadline(net_udp_conn* c, time_time t);

// net_udp_conn_set_read_deadline sets the deadline for reads from c.
so_error* net_udp_conn_set_read_deadline(net_udp_conn* c, time_time t);

// net_udp_conn_set_write_deadline sets the deadline for writes to c.
so_error* net_udp_conn_set_write_deadline(net_udp_conn* c, time_time t);

// net_udp_conn_local_addr returns the local address of c.
netip_addr_port net_udp_conn_local_addr(const net_udp_conn* c);

// net_udp_conn_remote_addr returns the peer of a connected c, or the zero
// value if c is not connected.
netip_addr_port net_udp_conn_remote_addr(const net_udp_conn* c);

// --- Unix sockets ---

// net_max_unix_path_len is the longest Unix socket path, in bytes. It is
// the portable limit: the system's address holds 104 bytes, the NUL
// included, on Apple and BSD systems, and 108 on Linux and Windows.
enum { net_max_unix_path_len = 103 };

// net_unix_conn is a Unix stream socket connection. The zero
// net_unix_conn is not open: its functions return net_err_invalid. After
// net_unix_conn_close, they return net_err_closed. Don't copy a
// connection once it is open.
//
// Its functions work as those of net_tcp_conn do.
typedef struct net_unix_conn {
    intptr_t sock;                         // file descriptor on POSIX, SOCKET on Windows
    time_time rdeadline, wdeadline;        // zero means none
    char path[net_max_unix_path_len + 1];  // the listener's socket path
    bool accepted;                         // from a listener rather than dialed
    bool open;
    bool closed;
} net_unix_conn;

// net_dial_unix connects to the listener at the socket path and stores the
// connection in c. The local end is unnamed. A path that is empty, longer
// than net_max_unix_path_len bytes or contains a NUL byte gives
// net_err_invalid. A missing
// path gives net_err_not_exist, and a socket file with no listener
// net_err_conn_refused.
so_error* net_dial_unix(so_string path, net_unix_conn* c);

so_error* net_unix_conn_read(net_unix_conn* c, so_bytes p, so_int* n);
so_error* net_unix_conn_write(net_unix_conn* c, so_bytes p, so_int* n);
so_error* net_unix_conn_close(net_unix_conn* c);
so_error* net_unix_conn_set_deadline(net_unix_conn* c, time_time t);
so_error* net_unix_conn_set_read_deadline(net_unix_conn* c, time_time t);
so_error* net_unix_conn_set_write_deadline(net_unix_conn* c, time_time t);

// net_unix_conn_local_addr returns the local socket path of c: the
// listener's path for an accepted connection and "" for a dialed one. The
// result is valid while c is.
so_string net_unix_conn_local_addr(const net_unix_conn* c);

// net_unix_conn_remote_addr returns the remote socket path of c: the
// listener's path for a dialed connection and "" for an accepted one. The
// result is valid while c is.
so_string net_unix_conn_remote_addr(const net_unix_conn* c);

io_reader net_unix_conn_as_reader(net_unix_conn* c);
io_writer net_unix_conn_as_writer(net_unix_conn* c);

// net_unix_listener is a Unix stream socket listener. The zero
// net_unix_listener is not open: its functions return net_err_invalid.
// After net_unix_listener_close, they return net_err_closed.
typedef struct net_unix_listener {
    intptr_t sock;                         // file descriptor on POSIX, SOCKET on Windows
    time_time deadline;                    // zero means none
    char path[net_max_unix_path_len + 1];  // the socket path
    bool open;
    bool closed;
} net_unix_listener;

// net_listen_unix listens on the socket path, creating the socket file,
// and stores the listener in l. Paths are limited as in net_dial_unix. If
// the path exists, even as a socket file left over by a process that
// didn't close its listener, it returns net_err_addr_in_use: remove a
// stale file first.
so_error* net_listen_unix(so_string path, net_unix_listener* l);

// net_unix_listener_accept waits for the next connection to l and stores
// it in c.
so_error* net_unix_listener_accept(net_unix_listener* l, net_unix_conn* c);

// net_unix_listener_close stops listening and removes the socket file;
// failing to remove it is not an error. Connections already accepted stay
// open. It returns net_err_closed if it has already been called.
so_error* net_unix_listener_close(net_unix_listener* l);

// net_unix_listener_set_deadline sets the deadline for accepting on l, as
// net_tcp_listener_set_deadline does.
so_error* net_unix_listener_set_deadline(net_unix_listener* l, time_time t);

// net_unix_listener_addr returns the socket path of l. The result is valid
// while l is.
so_string net_unix_listener_addr(const net_unix_listener* l);
