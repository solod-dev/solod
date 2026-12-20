// Conversion between netip_addr_port and socket addresses, shared by
// sys_posix.c and sys_windows.c. Include it after the platform's socket
// headers. Internal to the package.
#pragma once

#include "so/netip/netip.h"

#include <stddef.h>
#include <string.h>

// net__sockaddr_fill stores ap in ss as a sockaddr_in or sockaddr_in6 and
// returns its length, or 0 if ap has no valid address.
static inline int net__sockaddr_fill(struct sockaddr_storage* ss, netip_addr_port ap) {
    memset(ss, 0, sizeof *ss);
    if (netip_addr_is4(ap.addr)) {
        struct sockaddr_in* s4 = (struct sockaddr_in*)ss;
        s4->sin_family = AF_INET;
        s4->sin_port = htons(ap.port);
        so_byte ip[4];
        netip_addr_as4(ap.addr, ip);
        memcpy(&s4->sin_addr, ip, 4);
        return (int)sizeof *s4;
    }
    if (netip_addr_is6(ap.addr)) {
        struct sockaddr_in6* s6 = (struct sockaddr_in6*)ss;
        s6->sin6_family = AF_INET6;
        s6->sin6_port = htons(ap.port);
        so_byte ip[16];
        netip_addr_as16(ap.addr, ip);
        memcpy(&s6->sin6_addr, ip, 16);
        return (int)sizeof *s6;
    }
    return 0;
}

// net__sockaddr_addr_port returns the address in ss, or the zero value if it
// is neither IPv4 nor IPv6.
static inline netip_addr_port net__sockaddr_addr_port(const struct sockaddr_storage* ss) {
    if (ss->ss_family == AF_INET) {
        const struct sockaddr_in* s4 = (const struct sockaddr_in*)ss;
        so_byte ip[4];
        memcpy(ip, &s4->sin_addr, 4);
        return (netip_addr_port){netip_addr_from4(ip), ntohs(s4->sin_port)};
    }
    if (ss->ss_family == AF_INET6) {
        const struct sockaddr_in6* s6 = (const struct sockaddr_in6*)ss;
        so_byte ip[16];
        memcpy(ip, &s6->sin6_addr, 16);
        return (netip_addr_port){netip_addr_from16(ip), ntohs(s6->sin6_port)};
    }
    return (netip_addr_port){0};
}

// net__sockaddr_fill_unix stores the NUL-terminated path in sa and returns
// the address length, or 0 if path doesn't fit.
static inline int net__sockaddr_fill_unix(struct sockaddr_un* sa, const char* path) {
    memset(sa, 0, sizeof *sa);
    size_t n = strlen(path);
    if (n >= sizeof sa->sun_path) return 0;
    sa->sun_family = AF_UNIX;
    memcpy(sa->sun_path, path, n);
    return (int)(offsetof(struct sockaddr_un, sun_path) + n + 1);
}
