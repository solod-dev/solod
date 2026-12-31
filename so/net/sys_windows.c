// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// System calls for Windows (Winsock).

#if __STDC_HOSTED__ && defined(_WIN32)

#include "so/net/sys.h"

#include <winsock2.h>
#include <mstcpip.h>
#include <ws2tcpip.h>
#include <afunix.h>

#include <string.h>

#include "so/net/sockaddr.h"

// listen_backlog is the queue length of pending connections.
enum { listen_backlog = 128 };

// SIO_UDP_CONNRESET turns on or off the reporting of ICMP "port
// unreachable" replies as WSAECONNRESET on UDP sockets.
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif

// map_wsa returns the error for the Winsock error code e.
static so_error* map_wsa(int e) {
    switch (e) {
        case WSAEACCES:
            return &net_err_permission;
        // Unix socket calls may report file errors.
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
            return &net_err_not_exist;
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
        case WSAETIMEDOUT:
            return &net_err_timeout;
        case WSAEMSGSIZE:
            return &net_err_msg_too_long;
        default:
            return &net_err_io;
    }
}

// last_err returns the error for the last failed Winsock call, or
// net__err_would_block if the call would block.
static so_error* last_err(void) {
    int e = WSAGetLastError();
    return e == WSAEWOULDBLOCK ? &net__err_would_block : map_wsa(e);
}

// set_nonblock makes s non-blocking.
static so_error* set_nonblock(SOCKET s) {
    u_long one = 1;
    return ioctlsocket(s, (long)FIONBIO, &one) != 0 ? last_err() : NULL;
}

static INIT_ONCE wsa_once = INIT_ONCE_STATIC_INIT;
static int wsa_err;

static BOOL CALLBACK wsa_init(PINIT_ONCE once, PVOID param, PVOID* ctx) {
    WSADATA data;
    wsa_err = WSAStartup(MAKEWORD(2, 2), &data);
    return TRUE;
}

// wsa_start starts Winsock, which needs starting once per process before
// the first socket or lookup.
static so_error* wsa_start(void) {
    InitOnceExecuteOnce(&wsa_once, wsa_init, NULL, NULL);
    return wsa_err != 0 ? map_wsa(wsa_err) : NULL;
}

// no_connreset keeps an ICMP "port unreachable" reply, caused by an
// earlier datagram, from failing the next receive on the UDP socket s
// with WSAECONNRESET, as Go does. Otherwise one unreachable peer breaks
// a server's reads.
static so_error* no_connreset(SOCKET s) {
    BOOL off = FALSE;
    DWORD n = 0;
    return WSAIoctl(s, (DWORD)SIO_UDP_CONNRESET, &off, sizeof off, NULL, 0, &n, NULL, NULL) != 0 ? last_err() : NULL;
}

so_error* net__sys_socket(net__family f, bool udp, intptr_t* s) {
    so_error* err = wsa_start();
    if (err != NULL) return err;
    int af = f == net__unix ? AF_UNIX : f == net__inet6 ? AF_INET6
                                                        : AF_INET;
    int proto = f == net__unix ? 0 : udp ? IPPROTO_UDP
                                         : IPPROTO_TCP;
    // WSA_FLAG_OVERLAPPED, as socket() sets it: without it, wine blocks in
    // send on a full non-blocking socket instead of failing.
    SOCKET sock = WSASocketW(af, udp ? SOCK_DGRAM : SOCK_STREAM, proto, NULL, 0, WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT);
    if (sock == INVALID_SOCKET) return last_err();
    err = set_nonblock(sock);
    if (err == NULL && udp) err = no_connreset(sock);
    if (err != NULL) {
        closesocket(sock);
        return err;
    }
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

// wide_path converts the UTF-8 socket path to UTF-16 in buf.
static bool wide_path(const char* path, wchar_t buf[net_max_unix_path_len + 1]) {
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, buf, net_max_unix_path_len + 1) != 0;
}

// is_not_exist reports whether the Windows error code means the file or
// its parent directory does not exist.
static bool is_not_exist(DWORD e) {
    return e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND;
}

// parent_missing reports whether the parent directory of path does not exist.
static bool parent_missing(const char* path) {
    wchar_t wpath[net_max_unix_path_len + 1];
    if (!wide_path(path, wpath)) return false;
    wchar_t* slash = NULL;
    for (wchar_t* p = wpath; *p != L'\0'; p++) {
        if (*p == L'/' || *p == L'\\') slash = p;
    }
    if (slash == NULL) return false;
    // Keep the slash for root paths like "\a.sock" or "C:\a.sock".
    if (slash == wpath || (slash == wpath + 2 && wpath[1] == L':')) {
        slash[1] = L'\0';
    } else {
        *slash = L'\0';
    }
    return GetFileAttributesW(wpath) == INVALID_FILE_ATTRIBUTES && is_not_exist(GetLastError());
}

so_error* net__sys_bind_unix(intptr_t s, const char* path) {
    struct sockaddr_un sa;
    int len = net__sockaddr_fill_unix(&sa, path);
    if (len == 0) return &net_err_invalid;
    if (bind((SOCKET)s, (struct sockaddr*)&sa, len) == 0) return NULL;
    int e = WSAGetLastError();
    // Winsock has no ENOENT when a parent directory is missing.
    if (e != WSAEADDRINUSE && e != WSAEACCES && parent_missing(path)) return &net_err_not_exist;
    return map_wsa(e);
}

so_error* net__sys_listen(intptr_t s) {
    return listen((SOCKET)s, listen_backlog) != 0 ? last_err() : NULL;
}

so_error* net__sys_connect(intptr_t s, netip_addr_port addr) {
    struct sockaddr_storage ss;
    int len = net__sockaddr_fill(&ss, addr);
    // A connect in progress fails with WSAEWOULDBLOCK.
    return connect((SOCKET)s, (struct sockaddr*)&ss, len) != 0 ? last_err() : NULL;
}

so_error* net__sys_connect_unix(intptr_t s, const char* path) {
    struct sockaddr_un sa;
    int len = net__sockaddr_fill_unix(&sa, path);
    if (len == 0) return &net_err_invalid;
    // Winsock has no ENOENT: afunix reports WSAECONNREFUSED for a missing
    // socket and a generic error when a parent directory is missing.
    wchar_t wpath[net_max_unix_path_len + 1];
    if (!wide_path(path, wpath)) return &net_err_invalid;
    if (GetFileAttributesW(wpath) == INVALID_FILE_ATTRIBUTES && is_not_exist(GetLastError())) {
        return &net_err_not_exist;
    }
    return connect((SOCKET)s, (struct sockaddr*)&sa, len) != 0 ? last_err() : NULL;
}

so_error* net__sys_connect_result(intptr_t s) {
    int e = 0;
    int len = sizeof e;
    if (getsockopt((SOCKET)s, SOL_SOCKET, SO_ERROR, (char*)&e, &len) != 0) return last_err();
    return e != 0 ? map_wsa(e) : NULL;
}

so_error* net__sys_accept(intptr_t s, intptr_t* c, netip_addr_port* raddr) {
    struct sockaddr_storage ss;
    for (;;) {
        int len = sizeof ss;
        SOCKET sock = accept((SOCKET)s, (struct sockaddr*)&ss, &len);
        if (sock != INVALID_SOCKET) {
            // The accepted socket inherits the listener's attributes,
            // which already exclude inheritance by child processes.
            so_error* err = set_nonblock(sock);
            if (err != NULL) {
                closesocket(sock);
                return err;
            }
            *c = (intptr_t)sock;
            *raddr = net__sockaddr_addr_port(&ss);
            return NULL;
        }
        // A connection aborted before it was accepted is skipped, as in Go.
        int e = WSAGetLastError();
        if (e == WSAEWOULDBLOCK) return &net__err_would_block;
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

so_error* net__sys_recv_from(intptr_t s, so_byte* buf, so_int len, so_int* n, netip_addr_port* addr) {
    struct sockaddr_storage ss = {0};
    int sslen = sizeof ss;
    int ilen = len < INT_MAX ? (int)len : INT_MAX;
    int m = recvfrom((SOCKET)s, (char*)buf, ilen, 0, (struct sockaddr*)&ss, &sslen);
    bool cut = false;
    if (m == SOCKET_ERROR) {
        // A cut datagram fills buf and fails with WSAEMSGSIZE.
        if (WSAGetLastError() != WSAEMSGSIZE) return last_err();
        m = ilen;
        cut = true;
    }
    *n = m;
    if (addr != NULL) *addr = net__sockaddr_addr_port(&ss);
    return cut ? &net_err_msg_too_long : NULL;
}

so_error* net__sys_send_to(intptr_t s, const so_byte* buf, so_int len, netip_addr_port addr, so_int* n) {
    struct sockaddr_storage ss;
    int sslen = net__sockaddr_fill(&ss, addr);
    int m = sendto((SOCKET)s, (const char*)buf, len < INT_MAX ? (int)len : INT_MAX, 0, (struct sockaddr*)&ss, sslen);
    if (m == SOCKET_ERROR) return last_err();
    *n = m;
    return NULL;
}

so_error* net__sys_close(intptr_t s) {
    return closesocket((SOCKET)s) != 0 ? last_err() : NULL;
}

so_error* net__sys_unlink(const char* path) {
    // Socket paths are UTF-8, as in Go.
    wchar_t wpath[net_max_unix_path_len + 1];
    if (!wide_path(path, wpath)) return &net_err_invalid;
    if (DeleteFileW(wpath)) return NULL;
    return is_not_exist(GetLastError()) ? &net_err_not_exist : &net_err_io;
}

so_error* net__sys_wait(intptr_t s, bool write, int ms) {
    // select, not WSAPoll: WSAPoll doesn't report a failed connect on
    // older Windows, while select reports it in the except set. A Windows
    // fd_set is a list of sockets, so any socket fits.
    fd_set fds, efds;
    FD_ZERO(&fds);
    FD_ZERO(&efds);
    FD_SET((SOCKET)s, &fds);
    FD_SET((SOCKET)s, &efds);
    struct timeval tv = {.tv_sec = ms / 1000, .tv_usec = (ms % 1000) * 1000};
    int n = select(0, write ? NULL : &fds, write ? &fds : NULL, &efds, ms < 0 ? NULL : &tv);
    if (n > 0) return NULL;
    if (n == 0) return &net__err_would_block;
    return last_err();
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
    so_error* err = wsa_start();
    if (err != NULL) return err;
    // One socket type, or each address comes once per type.
    struct addrinfo hints = {.ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM};
    struct addrinfo* res = NULL;
    int rc = getaddrinfo(host, NULL, &hints, &res);
    switch (rc) {
        case 0:
            break;
        case WSAHOST_NOT_FOUND:
        case WSANO_DATA:
            return &net_err_no_such_host;
        default:
            return &net_err_io;
    }
    for (struct addrinfo* ai = res; ai != NULL; ai = ai->ai_next) add_addr(ai, addrs, n);
    freeaddrinfo(res);
    return *n > 0 ? NULL : &net_err_no_such_host;
}

so_error* net__sys_lookup_port(const char* name, uint16_t* port) {
    so_error* err = wsa_start();
    if (err != NULL) return err;
    // Winsock keeps the result in per-thread storage.
    struct servent* se = getservbyname(name, NULL);
    if (se == NULL) return &net_err_invalid_port;
    *port = ntohs((u_short)se->s_port);
    return NULL;
}

netip_addr_port net__sys_sockname(intptr_t s) {
    struct sockaddr_storage ss;
    int len = sizeof ss;
    if (getsockname((SOCKET)s, (struct sockaddr*)&ss, &len) != 0) return (netip_addr_port){0};
    return net__sockaddr_addr_port(&ss);
}

#endif  // __STDC_HOSTED__ && defined(_WIN32)
