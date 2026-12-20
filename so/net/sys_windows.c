// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// System calls for Windows (Winsock).

#if __STDC_HOSTED__ && defined(_WIN32)

#include "so/net/sys.h"

#include <winsock2.h>
#include <ws2tcpip.h>

#include "so/net/sockaddr.h"

// listen_backlog is the queue length of pending connections.
enum { listen_backlog = 128 };

// map_wsa returns the error for the Winsock error code e.
static so_error* map_wsa(int e) {
    switch (e) {
        case WSAEADDRINUSE:
            return &net_err_addr_in_use;
        case WSAEADDRNOTAVAIL:
            return &net_err_addr_not_avail;
        case WSAECONNREFUSED:
            return &net_err_conn_refused;
        case WSAECONNRESET:
            return &net_err_conn_reset;
        case WSAECONNABORTED:
            return &net_err_conn_aborted;
        case WSAESHUTDOWN:
            return &net_err_broken_pipe;
        case WSAEHOSTUNREACH:
        case WSAENETUNREACH:
            return &net_err_unreachable;
        default:
            return &net_err_io;
    }
}

// last_err returns the error for the last failed Winsock call.
static so_error* last_err(void) {
    return map_wsa(WSAGetLastError());
}

static INIT_ONCE wsa_once = INIT_ONCE_STATIC_INIT;
static int wsa_err;

static BOOL CALLBACK wsa_init(PINIT_ONCE once, PVOID param, PVOID* ctx) {
    WSADATA data;
    wsa_err = WSAStartup(MAKEWORD(2, 2), &data);
    return TRUE;
}

so_error* net__sys_tcp_socket(bool v6, intptr_t* s) {
    // Winsock needs starting once per process before the first socket.
    InitOnceExecuteOnce(&wsa_once, wsa_init, NULL, NULL);
    if (wsa_err != 0) return map_wsa(wsa_err);
    SOCKET sock = WSASocketW(v6 ? AF_INET6 : AF_INET, SOCK_STREAM, IPPROTO_TCP, NULL, 0, WSA_FLAG_NO_HANDLE_INHERIT);
    if (sock == INVALID_SOCKET) return last_err();
    *s = (intptr_t)sock;
    return NULL;
}

so_error* net__sys_bind(intptr_t s, netip_addr_port addr) {
    // No SO_REUSEADDR: on Windows it lets another socket take over a port
    // in use, and rebinding a recently closed port works without it.
    struct sockaddr_storage ss;
    int len = net__sockaddr_fill(&ss, addr);
    return bind((SOCKET)s, (struct sockaddr*)&ss, len) != 0 ? last_err() : NULL;
}

so_error* net__sys_listen(intptr_t s) {
    return listen((SOCKET)s, listen_backlog) != 0 ? last_err() : NULL;
}

so_error* net__sys_connect(intptr_t s, netip_addr_port addr) {
    struct sockaddr_storage ss;
    int len = net__sockaddr_fill(&ss, addr);
    return connect((SOCKET)s, (struct sockaddr*)&ss, len) != 0 ? last_err() : NULL;
}

so_error* net__sys_accept(intptr_t s, intptr_t* c, netip_addr_port* raddr) {
    struct sockaddr_storage ss;
    for (;;) {
        int len = sizeof ss;
        SOCKET sock = accept((SOCKET)s, (struct sockaddr*)&ss, &len);
        if (sock != INVALID_SOCKET) {
            // The accepted socket inherits the listener's attributes,
            // which already exclude inheritance by child processes.
            *c = (intptr_t)sock;
            *raddr = net__sockaddr_addr_port(&ss);
            return NULL;
        }
        // A connection aborted before it was accepted is skipped, as in Go.
        int e = WSAGetLastError();
        if (e != WSAECONNRESET && e != WSAECONNABORTED) return map_wsa(e);
    }
}

so_error* net__sys_recv(intptr_t s, so_byte* buf, so_int len, so_int* n) {
    int m = recv((SOCKET)s, (char*)buf, len < INT_MAX ? (int)len : INT_MAX, 0);
    if (m == SOCKET_ERROR) return last_err();
    *n = m;
    return NULL;
}

so_error* net__sys_send(intptr_t s, const so_byte* buf, so_int len, so_int* n) {
    int m = send((SOCKET)s, (const char*)buf, len < INT_MAX ? (int)len : INT_MAX, 0);
    if (m == SOCKET_ERROR) return last_err();
    *n = m;
    return NULL;
}

so_error* net__sys_close(intptr_t s) {
    return closesocket((SOCKET)s) != 0 ? last_err() : NULL;
}

netip_addr_port net__sys_sockname(intptr_t s) {
    struct sockaddr_storage ss;
    int len = sizeof ss;
    if (getsockname((SOCKET)s, (struct sockaddr*)&ss, &len) != 0) return (netip_addr_port){0};
    return net__sockaddr_addr_port(&ss);
}

#endif  // __STDC_HOSTED__ && defined(_WIN32)
