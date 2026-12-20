// Copyright 2020 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Package netip defines IP address, address-port and prefix value types.
// Ported from Go's net/netip.
//
// The types are small values, compared with the _equal functions and
// passed by value. Nothing in this package allocates memory. String
// functions write the result to the start of dst and return a view of it;
// they panic if dst lacks capacity (see the netip_max_* constants).
//
// IPv6 zones ("fe80::1%eth0") are not supported: parsing an address
// with a zone fails.
#pragma once

#include "so/builtin/builtin.h"

// --- Errors ---

// netip_err_addr reports an invalid IP address or prefix length.
extern so_error netip_err_addr;

// netip_err_addr_port reports an invalid address-port string.
extern so_error netip_err_addr_port;

// netip_err_prefix reports an invalid prefix string.
extern so_error netip_err_prefix;

// --- Sizes ---

enum {
    netip_max_addr_len = 39,       // ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff
    netip_max_addr_port_len = 47,  // [ffff:...:ffff]:65535
    netip_max_prefix_len = 43,     // ffff:...:ffff/128
};

// --- Addr ---

// netip_addr is an IPv4 or IPv6 address. Its fields are private.
//
// The zero netip_addr is not a valid IP address: it is distinct from
// both 0.0.0.0 and ::.
typedef struct netip_addr {
    // ip is the address in big-endian order. An IPv4 address is stored
    // as the IPv4-mapped IPv6 address ::ffff:a.b.c.d.
    uint8_t ip[16];
    // bitlen is 0 for the zero netip_addr, 32 for IPv4, 128 for IPv6.
    uint8_t bitlen;
} netip_addr;

// netip_addrs is a slice of addresses.
so_define_slice(netip_addrs, netip_addr);

// netip_parse_addr parses s as an IP address in dotted decimal
// ("192.0.2.1") or IPv6 ("2001:db8::68") form, and stores it in out.
// On failure, it stores the zero netip_addr and returns netip_err_addr.
so_error* netip_parse_addr(so_string s, netip_addr* out);

// netip_must_parse_addr is like netip_parse_addr but panics on error.
// It is intended for hard-coded addresses.
netip_addr netip_must_parse_addr(so_string s);

// netip_addr_from4 returns the IPv4 address given by the 4 bytes of b.
netip_addr netip_addr_from4(const so_byte b[4]);

// netip_addr_from16 returns the IPv6 address given by the 16 bytes of b.
// An IPv4-mapped IPv6 address stays IPv6; see netip_addr_unmap.
netip_addr netip_addr_from16(const so_byte b[16]);

// netip_addr_as4 stores an IPv4 or IPv4-mapped IPv6 address ip in the 4
// bytes of out. It panics if ip is the zero netip_addr or another IPv6
// address.
void netip_addr_as4(netip_addr ip, so_byte out[4]);

// netip_addr_as16 stores ip in the 16 bytes of out. An IPv4 address is
// stored as an IPv4-mapped IPv6 address, and the zero netip_addr as zeros.
void netip_addr_as16(netip_addr ip, so_byte out[16]);

// netip_ipv4_unspecified returns the IPv4 unspecified address 0.0.0.0.
netip_addr netip_ipv4_unspecified(void);

// netip_ipv6_unspecified returns the IPv6 unspecified address ::.
netip_addr netip_ipv6_unspecified(void);

// netip_ipv6_loopback returns the IPv6 loopback address ::1.
netip_addr netip_ipv6_loopback(void);

// netip_addr_is_valid reports whether ip is not the zero netip_addr.
static inline bool netip_addr_is_valid(netip_addr ip) {
    return ip.bitlen != 0;
}

// netip_addr_bit_len returns 32 for IPv4, 128 for IPv6 (including
// IPv4-mapped IPv6), and 0 for the zero netip_addr.
static inline so_int netip_addr_bit_len(netip_addr ip) {
    return ip.bitlen;
}

// netip_addr_is4 reports whether ip is an IPv4 address. It returns false
// for IPv4-mapped IPv6 addresses.
static inline bool netip_addr_is4(netip_addr ip) {
    return ip.bitlen == 32;
}

// netip_addr_is6 reports whether ip is an IPv6 address, including
// IPv4-mapped IPv6 addresses.
static inline bool netip_addr_is6(netip_addr ip) {
    return ip.bitlen == 128;
}

// netip_addr_is4_in6 reports whether ip is an IPv4-mapped IPv6 address,
// that is, whether it is in ::ffff:0:0/96.
bool netip_addr_is4_in6(netip_addr ip);

// netip_addr_unmap returns ip with any IPv4-mapped IPv6 prefix removed.
// That is, if ip is an IPv6 address wrapping an IPv4 address, it returns
// the wrapped IPv4 address. Otherwise it returns ip unmodified.
netip_addr netip_addr_unmap(netip_addr ip);

// netip_addr_equal reports whether a and b are the same IP address.
// An IPv4 address is not equal to the same address mapped to IPv6.
bool netip_addr_equal(netip_addr a, netip_addr b);

// netip_addr_compare returns -1, 0 or +1 depending on whether a sorts
// before, the same as, or after b. Addresses sort by bit length first,
// then by address.
so_int netip_addr_compare(netip_addr a, netip_addr b);

// netip_addr_is_loopback reports whether ip is a loopback address
// (127.0.0.0/8 or ::1).
bool netip_addr_is_loopback(netip_addr ip);

// netip_addr_is_multicast reports whether ip is a multicast address.
bool netip_addr_is_multicast(netip_addr ip);

// netip_addr_is_interface_local_multicast reports whether ip is an IPv6
// interface-local multicast address.
bool netip_addr_is_interface_local_multicast(netip_addr ip);

// netip_addr_is_link_local_multicast reports whether ip is a link-local
// multicast address.
bool netip_addr_is_link_local_multicast(netip_addr ip);

// netip_addr_is_link_local_unicast reports whether ip is a link-local
// unicast address.
bool netip_addr_is_link_local_unicast(netip_addr ip);

// netip_addr_is_global_unicast reports whether ip is a global unicast
// address: any valid address that is not unspecified, the IPv4 broadcast
// address, loopback, multicast or link-local unicast. Private addresses
// are global unicast addresses.
bool netip_addr_is_global_unicast(netip_addr ip);

// netip_addr_is_private reports whether ip is a private address according
// to RFC 1918 or RFC 4193: 10.0.0.0/8, 172.16.0.0/12, 192.168.0.0/16 or
// fc00::/7.
bool netip_addr_is_private(netip_addr ip);

// netip_addr_is_unspecified reports whether ip is 0.0.0.0 or ::. The zero
// netip_addr is not an unspecified address.
bool netip_addr_is_unspecified(netip_addr ip);

// netip_addr_next returns the address following ip, or the zero netip_addr
// if there is none.
netip_addr netip_addr_next(netip_addr ip);

// netip_addr_prev returns the address before ip, or the zero netip_addr if
// there is none.
netip_addr netip_addr_prev(netip_addr ip);

// netip_addr_string formats ip into dst as one of:
//
//   - "invalid IP" for the zero netip_addr (a static string, not in dst);
//   - dotted decimal for IPv4 ("192.0.2.1");
//   - "::ffff:1.2.3.4" for an IPv4-mapped IPv6 address;
//   - RFC 5952 form for other IPv6 addresses ("2001:db8::1").
//
// dst needs at most netip_max_addr_len bytes.
so_string netip_addr_string(netip_addr ip, so_bytes dst);

// --- AddrPort ---

// netip_addr_port is an IP address and a port number.
typedef struct netip_addr_port {
    netip_addr addr;
    uint16_t port;
} netip_addr_port;

// netip_parse_addr_port parses s as "1.2.3.4:80" or "[::1]:80" and stores
// the result in out. Both the address and the port must be numeric. On
// failure, it stores the zero netip_addr_port and returns
// netip_err_addr_port.
so_error* netip_parse_addr_port(so_string s, netip_addr_port* out);

// netip_must_parse_addr_port is like netip_parse_addr_port but panics on
// error. It is intended for hard-coded strings.
netip_addr_port netip_must_parse_addr_port(so_string s);

// netip_addr_port_is_valid reports whether p's address is valid. All
// ports are valid, including zero.
static inline bool netip_addr_port_is_valid(netip_addr_port p) {
    return p.addr.bitlen != 0;
}

// netip_addr_port_equal reports whether a and b have the same address and
// port.
bool netip_addr_port_equal(netip_addr_port a, netip_addr_port b);

// netip_addr_port_compare compares a and b by address, then by port.
so_int netip_addr_port_compare(netip_addr_port a, netip_addr_port b);

// netip_addr_port_string formats p into dst as "1.2.3.4:80" or
// "[::1]:80", or returns "invalid AddrPort" if the address is invalid.
// dst needs at most netip_max_addr_port_len bytes.
so_string netip_addr_port_string(netip_addr_port p, so_bytes dst);

// --- Prefix ---

// netip_prefix is an IP address prefix (CIDR) representing an IP network.
// Its fields are private.
//
// The first bits of the address are specified, the remaining bits match
// any address. Bits range from 0 to 32 for IPv4 and to 128 for IPv6.
typedef struct netip_prefix {
    netip_addr addr;
    // bits_plus_one is the prefix length plus one, or 0 if the prefix is
    // invalid.
    uint8_t bits_plus_one;
} netip_prefix;

// netip_parse_prefix parses s as a prefix in CIDR notation, such as
// "192.168.1.0/24" or "2001:db8::/32", and stores it in out. Host bits
// are not masked off; see netip_prefix_masked. On failure, it stores the
// zero netip_prefix and returns netip_err_prefix.
so_error* netip_parse_prefix(so_string s, netip_prefix* out);

// netip_must_parse_prefix is like netip_parse_prefix but panics on error.
// It is intended for hard-coded strings.
netip_prefix netip_must_parse_prefix(so_string s);

// netip_prefix_from returns a prefix of ip with the given length, without
// masking off host bits. If ip is invalid or bits is out of range, the
// prefix is invalid.
netip_prefix netip_prefix_from(netip_addr ip, so_int bits);

// netip_addr_prefix returns the prefix of ip with the given length, with
// host bits masked off, and stores it in out. If ip is the zero
// netip_addr, it stores the zero netip_prefix. If bits is out of range, it
// stores the zero netip_prefix and returns netip_err_addr.
so_error* netip_addr_prefix(netip_addr ip, so_int bits, netip_prefix* out);

// netip_prefix_addr returns p's address.
static inline netip_addr netip_prefix_addr(netip_prefix p) {
    return p.addr;
}

// netip_prefix_bits returns p's length, or -1 if p is invalid.
static inline so_int netip_prefix_bits(netip_prefix p) {
    return (so_int)p.bits_plus_one - 1;
}

// netip_prefix_is_valid reports whether p has a valid address and length.
static inline bool netip_prefix_is_valid(netip_prefix p) {
    return p.bits_plus_one > 0;
}

// netip_prefix_is_single_ip reports whether p contains exactly one address.
bool netip_prefix_is_single_ip(netip_prefix p);

// netip_prefix_equal reports whether a and b have the same address and
// length.
bool netip_prefix_equal(netip_prefix a, netip_prefix b);

// netip_prefix_compare compares a and b: invalid before valid, then IPv4
// before IPv6, then by masked address, then by length, then by unmasked
// address.
so_int netip_prefix_compare(netip_prefix a, netip_prefix b);

// netip_prefix_masked returns p with all but its first bits masked off,
// or the zero netip_prefix if p is invalid.
netip_prefix netip_prefix_masked(netip_prefix p);

// netip_prefix_contains reports whether the network p includes ip. An
// IPv4 address doesn't match an IPv6 prefix, and an IPv4-mapped IPv6
// address doesn't match an IPv4 prefix.
bool netip_prefix_contains(netip_prefix p, netip_addr ip);

// netip_prefix_overlaps reports whether p and o have any addresses in
// common. Prefixes of different address families never overlap.
bool netip_prefix_overlaps(netip_prefix p, netip_prefix o);

// netip_prefix_string formats p into dst in CIDR notation, or returns
// "invalid Prefix" if p is invalid. dst needs at most
// netip_max_prefix_len bytes.
so_string netip_prefix_string(netip_prefix p, so_bytes dst);
