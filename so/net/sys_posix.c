// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// System calls for POSIX systems.

#if __STDC_HOSTED__ && !defined(_WIN32)

#include "so/net/sys.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <sys/un.h>
#include <string.h>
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
        case ENOENT:
            return &net_err_not_exist;
        case EACCES:
        case EPERM:
            return &net_err_permission;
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
        case ETIMEDOUT:
            return &net_err_timeout;
        case EMSGSIZE:
            return &net_err_msg_too_long;
        default:
            return &net_err_io;
    }
}

// would_block reports whether the errno value e means that a call on a
// non-blocking socket would block.
static bool would_block(int e) {
    return e == EAGAIN || e == EWOULDBLOCK;
}

// prepare makes s non-blocking, makes child processes not inherit it and
// keeps writes to it from raising SIGPIPE.
static void prepare(int s) {
    fcntl(s, F_SETFL, fcntl(s, F_GETFL) | O_NONBLOCK);
    fcntl(s, F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
}

so_error* net__sys_socket(net__family f, bool udp, intptr_t* s) {
    int af = f == net__unix ? AF_UNIX : f == net__inet6 ? AF_INET6
                                                        : AF_INET;
    int fd = socket(af, udp ? SOCK_DGRAM : SOCK_STREAM, 0);
    if (fd < 0) return map_errno(errno);
    prepare(fd);
    if (f != net__unix && !udp) {
        // Allow binding a port that a recently closed socket still holds.
        // Not for UDP, where it would let two sockets share a port.
        int one = 1;
        setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    }
    *s = fd;
    return NULL;
}

so_error* net__sys_bind(intptr_t s, netip_addr_port addr) {
    struct sockaddr_storage ss;
    socklen_t len = (socklen_t)net__sockaddr_fill(&ss, addr);
    return bind((int)s, (struct sockaddr*)&ss, len) != 0 ? map_errno(errno) : NULL;
}

so_error* net__sys_bind_unix(intptr_t s, const char* path) {
    struct sockaddr_un sa;
    socklen_t len = (socklen_t)net__sockaddr_fill_unix(&sa, path);
    if (len == 0) return &net_err_invalid;
    return bind((int)s, (struct sockaddr*)&sa, len) != 0 ? map_errno(errno) : NULL;
}

so_error* net__sys_listen(intptr_t s) {
    return listen((int)s, listen_backlog) != 0 ? map_errno(errno) : NULL;
}

// connect_to starts connecting s to the socket address sa of length len.
static so_error* connect_to(intptr_t s, const void* sa, socklen_t len) {
    if (connect((int)s, sa, len) == 0) return NULL;
    // An interrupted connect keeps going in the background, like one in
    // progress: calling connect again would fail with EALREADY. EAGAIN is
    // not in progress: Linux reports a full Unix listener's queue with it,
    // and it goes to net_err_io, as in Go.
    if (errno == EINPROGRESS || errno == EINTR) return &net__err_would_block;
    return map_errno(errno);
}

so_error* net__sys_connect(intptr_t s, netip_addr_port addr) {
    struct sockaddr_storage ss;
    socklen_t len = (socklen_t)net__sockaddr_fill(&ss, addr);
    return connect_to(s, &ss, len);
}

so_error* net__sys_connect_unix(intptr_t s, const char* path) {
    struct sockaddr_un sa;
    socklen_t len = (socklen_t)net__sockaddr_fill_unix(&sa, path);
    if (len == 0) return &net_err_invalid;
    return connect_to(s, &sa, len);
}

so_error* net__sys_connect_result(intptr_t s) {
    int e = 0;
    socklen_t len = sizeof e;
    if (getsockopt((int)s, SOL_SOCKET, SO_ERROR, &e, &len) != 0) return map_errno(errno);
    return e != 0 ? map_errno(e) : NULL;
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
        if (would_block(errno)) return &net__err_would_block;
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
        if (would_block(errno)) return &net__err_would_block;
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
        if (would_block(errno)) return &net__err_would_block;
        if (errno != EINTR) return map_errno(errno);
    }
}

so_error* net__sys_recv_from(intptr_t s, so_byte* buf, so_int len, so_int* n, netip_addr_port* addr) {
    // recvmsg rather than recvfrom, for the MSG_TRUNC flag that reports a
    // cut datagram.
    struct sockaddr_storage ss;
    struct iovec iov = {.iov_base = buf, .iov_len = (size_t)len};
    for (;;) {
        struct msghdr msg = {.msg_name = &ss, .msg_namelen = sizeof ss, .msg_iov = &iov, .msg_iovlen = 1};
        ssize_t m = recvmsg((int)s, &msg, 0);
        if (m >= 0) {
            *n = (so_int)m;
            if (addr != NULL) *addr = net__sockaddr_addr_port(&ss);
            return (msg.msg_flags & MSG_TRUNC) != 0 ? &net_err_msg_too_long : NULL;
        }
        if (would_block(errno)) return &net__err_would_block;
        if (errno != EINTR) return map_errno(errno);
    }
}

so_error* net__sys_send_to(intptr_t s, const so_byte* buf, so_int len, netip_addr_port addr, so_int* n) {
    struct sockaddr_storage ss;
    socklen_t sslen = (socklen_t)net__sockaddr_fill(&ss, addr);
    for (;;) {
        ssize_t m = sendto((int)s, buf, (size_t)len, MSG_NOSIGNAL, (struct sockaddr*)&ss, sslen);
        if (m >= 0) {
            *n = (so_int)m;
            return NULL;
        }
        if (would_block(errno)) return &net__err_would_block;
        if (errno != EINTR) return map_errno(errno);
    }
}

so_error* net__sys_close(intptr_t s) {
    // Not retried on EINTR: the descriptor is released either way.
    return close((int)s) != 0 ? map_errno(errno) : NULL;
}

so_error* net__sys_unlink(const char* path) {
    return unlink(path) != 0 ? map_errno(errno) : NULL;
}

so_error* net__sys_wait(intptr_t s, bool write, int ms) {
    struct pollfd pfd = {.fd = (int)s, .events = write ? POLLOUT : POLLIN};
    int n = poll(&pfd, 1, ms);
    if (n > 0) return NULL;
    // A signal ends the wait early; the caller waits again.
    if (n == 0 || errno == EINTR) return &net__err_would_block;
    return map_errno(errno);
}

// add_addr appends the address in ai to addrs, unless addrs is full or
// already holds it.
static void add_addr(const struct addrinfo* ai, netip_addrs addrs, so_int* n) {
    if (*n == addrs.len || (size_t)ai->ai_addrlen > sizeof(struct sockaddr_storage)) return;
    struct sockaddr_storage ss = {0};
    memcpy(&ss, ai->ai_addr, (size_t)ai->ai_addrlen);
    netip_addr ip = net__sockaddr_addr_port(&ss).addr;
    if (!netip_addr_is_valid(ip)) return;
    for (so_int i = 0; i < *n; i++) {
        if (netip_addr_equal(addrs.data[i], ip)) return;
    }
    addrs.data[(*n)++] = ip;
}

so_error* net__sys_lookup_host(netip_addrs addrs, const char* host, so_int* n) {
    // One socket type, or each address comes once per type.
    struct addrinfo hints = {.ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM};
    struct addrinfo* res = NULL;
    int rc = getaddrinfo(host, NULL, &hints, &res);
    switch (rc) {
        case 0:
            break;
        case EAI_NONAME:
#if defined(EAI_NODATA) && EAI_NODATA != EAI_NONAME
        case EAI_NODATA:
#endif
            return &net_err_no_such_host;
        default:
            return &net_err_io;
    }
    for (struct addrinfo* ai = res; ai != NULL; ai = ai->ai_next) add_addr(ai, addrs, n);
    freeaddrinfo(res);
    return *n > 0 ? NULL : &net_err_no_such_host;
}

so_error* net__sys_lookup_port(const char* name, uint16_t* port) {
    // Not thread-safe: getservbyname returns static storage, and the
    // reentrant variants differ between systems.
    struct servent* se = getservbyname(name, NULL);
    if (se == NULL) return &net_err_invalid_port;
    *port = ntohs((uint16_t)se->s_port);
    return NULL;
}

netip_addr_port net__sys_sockname(intptr_t s) {
    struct sockaddr_storage ss;
    socklen_t len = sizeof ss;
    if (getsockname((int)s, (struct sockaddr*)&ss, &len) != 0) return (netip_addr_port){0};
    return net__sockaddr_addr_port(&ss);
}

#endif  // __STDC_HOSTED__ && !defined(_WIN32)
