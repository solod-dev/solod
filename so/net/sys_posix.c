// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// System calls for POSIX systems.

#if __STDC_HOSTED__ && !defined(_WIN32)

#include "so/net/sys.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include "so/net/sockaddr.h"

// listen_backlog is the queue length of pending connections.
enum { listen_backlog = 128 };

// MSG_NOSIGNAL keeps send from raising SIGPIPE on Linux. Apple and BSD
// systems without it use the SO_NOSIGPIPE socket option instead.
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

// map_errno returns the error for the errno value e.
static so_error* map_errno(int e) {
    switch (e) {
        case EADDRINUSE:
            return &net_err_addr_in_use;
        case EADDRNOTAVAIL:
            return &net_err_addr_not_avail;
        case ECONNREFUSED:
            return &net_err_conn_refused;
        case ECONNRESET:
            return &net_err_conn_reset;
        case ECONNABORTED:
            return &net_err_conn_aborted;
        case EPIPE:
            return &net_err_broken_pipe;
        case EHOSTUNREACH:
        case ENETUNREACH:
            return &net_err_unreachable;
        default:
            return &net_err_io;
    }
}

// prepare makes child processes not inherit s and keeps writes to s from
// raising SIGPIPE.
static void prepare(int s) {
    fcntl(s, F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
}

so_error* net__sys_tcp_socket(bool v6, intptr_t* s) {
    int fd = socket(v6 ? AF_INET6 : AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return map_errno(errno);
    prepare(fd);
    *s = fd;
    return NULL;
}

so_error* net__sys_bind(intptr_t s, netip_addr_port addr) {
    struct sockaddr_storage ss;
    socklen_t len = (socklen_t)net__sockaddr_fill(&ss, addr);
    // Allow binding a port that a recently closed socket still holds.
    int one = 1;
    setsockopt((int)s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    return bind((int)s, (struct sockaddr*)&ss, len) != 0 ? map_errno(errno) : NULL;
}

so_error* net__sys_listen(intptr_t s) {
    return listen((int)s, listen_backlog) != 0 ? map_errno(errno) : NULL;
}

so_error* net__sys_connect(intptr_t s, netip_addr_port addr) {
    struct sockaddr_storage ss;
    socklen_t len = (socklen_t)net__sockaddr_fill(&ss, addr);
    // Unlike other calls, connect is not retried on EINTR: the interrupted
    // connect keeps going in the background, and calling it again returns
    // EALREADY. Doing it right needs poll and SO_ERROR; not worth it for
    // this rare case.
    return connect((int)s, (struct sockaddr*)&ss, len) != 0 ? map_errno(errno) : NULL;
}

so_error* net__sys_accept(intptr_t s, intptr_t* c, netip_addr_port* raddr) {
    struct sockaddr_storage ss;
    for (;;) {
        socklen_t len = sizeof ss;
        int fd = accept((int)s, (struct sockaddr*)&ss, &len);
        if (fd >= 0) {
            prepare(fd);
            *c = fd;
            *raddr = net__sockaddr_addr_port(&ss);
            return NULL;
        }
        // A connection aborted before it was accepted is skipped, as in Go.
        if (errno != EINTR && errno != ECONNABORTED) return map_errno(errno);
    }
}

so_error* net__sys_recv(intptr_t s, so_byte* buf, so_int len, so_int* n) {
    for (;;) {
        ssize_t m = recv((int)s, buf, (size_t)len, 0);
        if (m >= 0) {
            *n = (so_int)m;
            return NULL;
        }
        if (errno != EINTR) return map_errno(errno);
    }
}

so_error* net__sys_send(intptr_t s, const so_byte* buf, so_int len, so_int* n) {
    for (;;) {
        ssize_t m = send((int)s, buf, (size_t)len, MSG_NOSIGNAL);
        if (m >= 0) {
            *n = (so_int)m;
            return NULL;
        }
        if (errno != EINTR) return map_errno(errno);
    }
}

so_error* net__sys_close(intptr_t s) {
    // Not retried on EINTR: the descriptor is released either way.
    return close((int)s) != 0 ? map_errno(errno) : NULL;
}

netip_addr_port net__sys_sockname(intptr_t s) {
    struct sockaddr_storage ss;
    socklen_t len = sizeof ss;
    if (getsockname((int)s, (struct sockaddr*)&ss, &len) != 0) return (netip_addr_port){0};
    return net__sockaddr_addr_port(&ss);
}

#endif  // __STDC_HOSTED__ && !defined(_WIN32)
