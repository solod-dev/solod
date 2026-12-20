// Copyright 2020 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/netip/netip.h"
#include "so/strconv/strconv.h"
#include "so/strings/strings.h"

so_error netip_err_addr = errors_new("netip: invalid IP address");
so_error netip_err_addr_port = errors_new("netip: invalid ip:port");
so_error netip_err_prefix = errors_new("netip: invalid prefix");

// --- Construction ---

netip_addr netip_addr_from4(const so_byte b[4]) {
    netip_addr ip = {.ip = {[10] = 0xff, [11] = 0xff}, .bitlen = 32};
    memcpy(ip.ip + 12, b, 4);
    return ip;
}

netip_addr netip_addr_from16(const so_byte b[16]) {
    netip_addr ip = {.bitlen = 128};
    memcpy(ip.ip, b, 16);
    return ip;
}

void netip_addr_as4(netip_addr ip, so_byte out[4]) {
    if (ip.bitlen == 0) so_panic("netip: as4 called on IP zero value");
    if (ip.bitlen != 32 && !netip_addr_is4_in6(ip)) so_panic("netip: as4 called on IPv6 address");
    memcpy(out, ip.ip + 12, 4);
}

void netip_addr_as16(netip_addr ip, so_byte out[16]) {
    memcpy(out, ip.ip, 16);
}

netip_addr netip_ipv4_unspecified(void) {
    return netip_addr_from4((so_byte[4]){0});
}

netip_addr netip_ipv6_unspecified(void) {
    return (netip_addr){.bitlen = 128};
}

netip_addr netip_ipv6_loopback(void) {
    return (netip_addr){.ip = {[15] = 1}, .bitlen = 128};
}

// --- Parsing ---

// parse_ipv4 parses s as a dotted decimal IPv4 address into the 4 bytes of
// out. Octets must not have leading zeros.
static bool parse_ipv4(so_string s, uint8_t out[4]) {
    so_int val = 0, pos = 0, digits = 0;
    for (so_int i = 0; i < s.len; i++) {
        so_byte c = s.data[i];
        if (c >= '0' && c <= '9') {
            if (digits == 1 && val == 0) return false;  // leading zero
            val = val * 10 + (c - '0');
            digits++;
            if (val > 255) return false;
        } else if (c == '.') {
            // .1.2.3, 1.2.3., 1..2.3, 1.2.3.4.5
            if (i == 0 || i == s.len - 1 || s.data[i - 1] == '.' || pos == 3) return false;
            out[pos++] = (uint8_t)val;
            val = 0;
            digits = 0;
        } else {
            return false;
        }
    }
    if (pos < 3) return false;
    out[3] = (uint8_t)val;
    return true;
}

// hex_digit returns the value of the hex digit c, or -1.
static int hex_digit(so_byte c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// parse_ipv6 parses s as an IPv6 address into the 16 bytes of out.
static bool parse_ipv6(so_string s, uint8_t out[16]) {
    memset(out, 0, 16);
    so_int ellipsis = -1;  // position of the ellipsis in out

    // A leading ellipsis, maybe the whole address.
    if (s.len >= 2 && s.data[0] == ':' && s.data[1] == ':') {
        ellipsis = 0;
        s = so_string_slice(s, 2, s.len);
        if (s.len == 0) return true;
    }

    // Hex groups, each followed by a colon.
    so_int i = 0;
    while (i < 16) {
        so_int off = 0;
        uint32_t acc = 0;
        for (; off < s.len; off++) {
            int d = hex_digit(s.data[off]);
            if (d < 0) break;
            if (off > 3) return false;  // more than 4 digits
            acc = (acc << 4) + (uint32_t)d;
        }
        if (off == 0) return false;  // no digits

        // A dot starts a trailing IPv4 address.
        if (off < s.len && s.data[off] == '.') {
            if (ellipsis < 0 && i != 12) return false;  // not the right place
            if (i + 4 > 16) return false;               // not enough room
            if (!parse_ipv4(s, out + i)) return false;
            s.len = 0;
            i += 4;
            break;
        }

        out[i] = (uint8_t)(acc >> 8);
        out[i + 1] = (uint8_t)acc;
        i += 2;

        s = so_string_slice(s, off, s.len);
        if (s.len == 0) break;

        // Otherwise there must be a colon and more.
        if (s.data[0] != ':' || s.len == 1) return false;
        s = so_string_slice(s, 1, s.len);

        if (s.data[0] == ':') {
            if (ellipsis >= 0) return false;  // a second ellipsis
            ellipsis = i;
            s = so_string_slice(s, 1, s.len);
            if (s.len == 0) break;  // a trailing ellipsis
        }
    }

    // The whole string must be used.
    if (s.len != 0) return false;

    if (i < 16) {
        // Expand the ellipsis.
        if (ellipsis < 0) return false;
        so_int n = 16 - i;
        memmove(out + ellipsis + n, out + ellipsis, (size_t)(i - ellipsis));
        memset(out + ellipsis, 0, (size_t)n);
    } else if (ellipsis >= 0) {
        // An ellipsis must stand for at least one zero group.
        return false;
    }
    return true;
}

so_error* netip_parse_addr(so_string s, netip_addr* out) {
    uint8_t b[16];
    *out = (netip_addr){0};
    for (so_int i = 0; i < s.len; i++) {
        switch (s.data[i]) {
            case '.':
                if (!parse_ipv4(s, b)) return &netip_err_addr;
                *out = netip_addr_from4(b);
                return NULL;
            case ':':
                if (!parse_ipv6(s, b)) return &netip_err_addr;
                *out = netip_addr_from16(b);
                return NULL;
        }
    }
    return &netip_err_addr;
}

netip_addr netip_must_parse_addr(so_string s) {
    netip_addr ip;
    so_error* err = netip_parse_addr(s, &ip);
    if (err) so_panic(err->msg);
    return ip;
}

// --- Properties ---

bool netip_addr_is4_in6(netip_addr ip) {
    static const uint8_t prefix[12] = {[10] = 0xff, [11] = 0xff};
    return ip.bitlen == 128 && memcmp(ip.ip, prefix, 12) == 0;
}

netip_addr netip_addr_unmap(netip_addr ip) {
    if (netip_addr_is4_in6(ip)) ip.bitlen = 32;
    return ip;
}

bool netip_addr_equal(netip_addr a, netip_addr b) {
    return a.bitlen == b.bitlen && memcmp(a.ip, b.ip, 16) == 0;
}

so_int netip_addr_compare(netip_addr a, netip_addr b) {
    if (a.bitlen != b.bitlen) return a.bitlen < b.bitlen ? -1 : 1;
    int c = memcmp(a.ip, b.ip, 16);
    return (c > 0) - (c < 0);
}

bool netip_addr_is_loopback(netip_addr ip) {
    ip = netip_addr_unmap(ip);
    if (ip.bitlen == 32) return ip.ip[12] == 127;
    if (ip.bitlen == 128) return netip_addr_equal(ip, netip_ipv6_loopback());
    return false;
}

bool netip_addr_is_multicast(netip_addr ip) {
    ip = netip_addr_unmap(ip);
    if (ip.bitlen == 32) return (ip.ip[12] & 0xf0) == 0xe0;
    if (ip.bitlen == 128) return ip.ip[0] == 0xff;
    return false;
}

bool netip_addr_is_interface_local_multicast(netip_addr ip) {
    return ip.bitlen == 128 && !netip_addr_is4_in6(ip) && ip.ip[0] == 0xff && (ip.ip[1] & 0x0f) == 0x01;
}

bool netip_addr_is_link_local_multicast(netip_addr ip) {
    ip = netip_addr_unmap(ip);
    if (ip.bitlen == 32) return ip.ip[12] == 224 && ip.ip[13] == 0 && ip.ip[14] == 0;
    if (ip.bitlen == 128) return ip.ip[0] == 0xff && (ip.ip[1] & 0x0f) == 0x02;
    return false;
}

bool netip_addr_is_link_local_unicast(netip_addr ip) {
    ip = netip_addr_unmap(ip);
    if (ip.bitlen == 32) return ip.ip[12] == 169 && ip.ip[13] == 254;
    if (ip.bitlen == 128) return ip.ip[0] == 0xfe && (ip.ip[1] & 0xc0) == 0x80;
    return false;
}

bool netip_addr_is_global_unicast(netip_addr ip) {
    if (ip.bitlen == 0) return false;
    ip = netip_addr_unmap(ip);
    if (ip.bitlen == 32) {
        static const so_byte broadcast[4] = {255, 255, 255, 255};
        if (netip_addr_equal(ip, netip_ipv4_unspecified()) || netip_addr_equal(ip, netip_addr_from4(broadcast))) {
            return false;
        }
    }
    return !netip_addr_equal(ip, netip_ipv6_unspecified()) && !netip_addr_is_loopback(ip) &&
           !netip_addr_is_multicast(ip) && !netip_addr_is_link_local_unicast(ip);
}

bool netip_addr_is_private(netip_addr ip) {
    ip = netip_addr_unmap(ip);
    if (ip.bitlen == 32) {
        const uint8_t* v4 = ip.ip + 12;
        return v4[0] == 10 || (v4[0] == 172 && (v4[1] & 0xf0) == 16) || (v4[0] == 192 && v4[1] == 168);
    }
    if (ip.bitlen == 128) return (ip.ip[0] & 0xfe) == 0xfc;
    return false;
}

bool netip_addr_is_unspecified(netip_addr ip) {
    return netip_addr_equal(ip, netip_ipv4_unspecified()) || netip_addr_equal(ip, netip_ipv6_unspecified());
}

// --- Arithmetic ---

netip_addr netip_addr_next(netip_addr ip) {
    // IPv4 addresses count in their last 4 bytes only.
    int first = ip.bitlen == 32 ? 12 : 0;
    for (int i = 15; i >= first; i--) {
        if (++ip.ip[i] != 0) return ip;
    }
    return (netip_addr){0};  // overflow
}

netip_addr netip_addr_prev(netip_addr ip) {
    int first = ip.bitlen == 32 ? 12 : 0;
    for (int i = 15; i >= first; i--) {
        if (ip.ip[i]-- != 0) return ip;
    }
    return (netip_addr){0};  // underflow
}

static void mask_addr(netip_addr* ip, so_int bits) {
    for (so_int i = 0; i < 16; i++) {
        so_int keep = bits - i * 8;  // bits to keep in byte i
        if (keep >= 8) continue;
        ip->ip[i] = (uint8_t)(keep <= 0 ? 0 : ip->ip[i] & (0xff << (8 - keep)));
    }
}

// --- Formatting ---

// append_decimal appends the decimal form of x to b.
static so_bytes append_decimal(so_bytes b, uint8_t x) {
    if (x >= 100) b = so_append(b, (so_byte)('0' + x / 100));
    if (x >= 10) b = so_append(b, (so_byte)('0' + x / 10 % 10));
    return so_append(b, (so_byte)('0' + x % 10));
}

// append_hex appends the lowercase hex form of x without leading zeros.
static so_bytes append_hex(so_bytes b, uint16_t x) {
    static const char digits[] = "0123456789abcdef";
    for (int shift = 12; shift > 0; shift -= 4) {
        if (x >> shift) b = so_append(b, (so_byte)digits[x >> shift & 0xf]);
    }
    return so_append(b, (so_byte)digits[x & 0xf]);
}

static so_bytes append4(so_bytes b, const uint8_t v4[4]) {
    for (int i = 0; i < 4; i++) {
        if (i > 0) b = so_append(b, '.');
        b = append_decimal(b, v4[i]);
    }
    return b;
}

// append6 appends ip in RFC 5952 form: no leading zeros, the longest run
// of two or more zero groups replaced by "::".
static so_bytes append6(so_bytes b, const uint8_t ip[16]) {
    uint16_t g[8];
    for (int i = 0; i < 8; i++) g[i] = (uint16_t)(ip[2 * i] << 8 | ip[2 * i + 1]);
    int zero_start = -1, zero_len = 1;
    for (int i = 0; i < 8; i++) {
        int j = i;
        while (j < 8 && g[j] == 0) j++;
        if (j - i > zero_len) {
            zero_start = i;
            zero_len = j - i;
        }
    }
    for (int i = 0; i < 8; i++) {
        if (i == zero_start) {
            b = so_append(b, ':', ':');
            i += zero_len - 1;
            continue;
        }
        if (i > 0 && i != zero_start + zero_len) b = so_append(b, ':');
        b = append_hex(b, g[i]);
    }
    return b;
}

static so_bytes append_addr(so_bytes b, netip_addr ip) {
    if (ip.bitlen == 32) return append4(b, ip.ip + 12);
    if (netip_addr_is4_in6(ip)) {
        b = so_extend(b, so_str("::ffff:"));
        return append4(b, ip.ip + 12);
    }
    return append6(b, ip.ip);
}

so_string netip_addr_string(netip_addr ip, so_bytes dst) {
    if (ip.bitlen == 0) return so_str("invalid IP");
    return so_bytes_string(append_addr(so_slice(dst, 0, 0), ip));
}

// --- Addr-port ---

so_error* netip_parse_addr_port(so_string s, netip_addr_port* out) {
    *out = (netip_addr_port){0};
    // Split "ip:port" or "[ip]:port" at the last colon.
    so_int i = strings_last_index_byte(s, ':');
    if (i < 0) return &netip_err_addr_port;
    so_string ip = so_string_slice(s, 0, i);
    so_string port = so_string_slice(s, i + 1, s.len);
    if (ip.len == 0 || port.len == 0) return &netip_err_addr_port;
    bool v6 = false;
    if (ip.data[0] == '[') {
        if (ip.len < 2 || ip.data[ip.len - 1] != ']') return &netip_err_addr_port;
        ip = so_string_slice(ip, 1, ip.len - 1);
        v6 = true;
    }

    uint64_t port16;
    if (strconv_parse_uint(port, 10, 16, &port16) != NULL) return &netip_err_addr_port;
    netip_addr addr;
    if (netip_parse_addr(ip, &addr) != NULL) return &netip_err_addr_port;
    // IPv6 needs brackets, IPv4 must not have them.
    if (v6 != netip_addr_is6(addr)) return &netip_err_addr_port;
    *out = (netip_addr_port){addr, (uint16_t)port16};
    return NULL;
}

netip_addr_port netip_must_parse_addr_port(so_string s) {
    netip_addr_port p;
    so_error* err = netip_parse_addr_port(s, &p);
    if (err) so_panic(err->msg);
    return p;
}

bool netip_addr_port_equal(netip_addr_port a, netip_addr_port b) {
    return netip_addr_equal(a.addr, b.addr) && a.port == b.port;
}

so_int netip_addr_port_compare(netip_addr_port a, netip_addr_port b) {
    so_int c = netip_addr_compare(a.addr, b.addr);
    if (c != 0) return c;
    return (a.port > b.port) - (a.port < b.port);
}

so_string netip_addr_port_string(netip_addr_port p, so_bytes dst) {
    if (!netip_addr_port_is_valid(p)) return so_str("invalid AddrPort");
    so_bytes b = so_slice(dst, 0, 0);
    if (netip_addr_is4(p.addr)) {
        b = append_addr(b, p.addr);
    } else {
        b = so_append(b, '[');
        b = append_addr(b, p.addr);
        b = so_append(b, ']');
    }
    b = so_append(b, ':');
    b = strconv_append_uint(b, p.port, 10);
    return so_bytes_string(b);
}

// --- Prefix ---

netip_prefix netip_prefix_from(netip_addr ip, so_int bits) {
    netip_prefix p = {.addr = ip};
    if (ip.bitlen != 0 && bits >= 0 && bits <= ip.bitlen) p.bits_plus_one = (uint8_t)(bits + 1);
    return p;
}

so_error* netip_addr_prefix(netip_addr ip, so_int bits, netip_prefix* out) {
    *out = (netip_prefix){0};
    if (bits < 0) return &netip_err_addr;
    if (ip.bitlen == 0) return NULL;
    if (bits > ip.bitlen) return &netip_err_addr;
    // IPv4 bits start after the 12-byte IPv4-mapped prefix.
    mask_addr(&ip, ip.bitlen == 32 ? bits + 96 : bits);
    *out = netip_prefix_from(ip, bits);
    return NULL;
}

so_error* netip_parse_prefix(so_string s, netip_prefix* out) {
    *out = (netip_prefix){0};
    so_int i = strings_last_index_byte(s, '/');
    if (i < 0) return &netip_err_prefix;
    netip_addr ip;
    if (netip_parse_addr(so_string_slice(s, 0, i), &ip) != NULL) return &netip_err_prefix;
    so_string bits_str = so_string_slice(s, i + 1, s.len);
    // No sign and no leading zeros.
    if (bits_str.len > 1 && (bits_str.data[0] < '1' || bits_str.data[0] > '9')) return &netip_err_prefix;
    so_int bits;
    if (strconv_atoi(bits_str, &bits) != NULL) return &netip_err_prefix;
    if (bits < 0 || bits > ip.bitlen) return &netip_err_prefix;
    *out = netip_prefix_from(ip, bits);
    return NULL;
}

netip_prefix netip_must_parse_prefix(so_string s) {
    netip_prefix p;
    so_error* err = netip_parse_prefix(s, &p);
    if (err) so_panic(err->msg);
    return p;
}

bool netip_prefix_is_single_ip(netip_prefix p) {
    return netip_prefix_is_valid(p) && netip_prefix_bits(p) == p.addr.bitlen;
}

bool netip_prefix_equal(netip_prefix a, netip_prefix b) {
    return netip_addr_equal(a.addr, b.addr) && a.bits_plus_one == b.bits_plus_one;
}

so_int netip_prefix_compare(netip_prefix a, netip_prefix b) {
    // The masked addresses also order invalid before valid and IPv4
    // before IPv6.
    so_int c = netip_addr_compare(netip_prefix_masked(a).addr, netip_prefix_masked(b).addr);
    if (c != 0) return c;
    so_int ab = netip_prefix_bits(a), bb = netip_prefix_bits(b);
    if (ab != bb) return ab < bb ? -1 : 1;
    return netip_addr_compare(a.addr, b.addr);
}

netip_prefix netip_prefix_masked(netip_prefix p) {
    netip_prefix m;
    netip_addr_prefix(p.addr, netip_prefix_bits(p), &m);
    return m;
}

bool netip_prefix_contains(netip_prefix p, netip_addr ip) {
    if (!netip_prefix_is_valid(p) || ip.bitlen != p.addr.bitlen) return false;
    // Compare the masked addresses.
    netip_prefix m = netip_prefix_masked(p);
    mask_addr(&ip, ip.bitlen == 32 ? netip_prefix_bits(p) + 96 : netip_prefix_bits(p));
    return netip_addr_equal(ip, m.addr);
}

bool netip_prefix_overlaps(netip_prefix p, netip_prefix o) {
    if (!netip_prefix_is_valid(p) || !netip_prefix_is_valid(o)) return false;
    if (netip_prefix_equal(p, o)) return true;
    if (netip_addr_is4(p.addr) != netip_addr_is4(o.addr)) return false;
    so_int pb = netip_prefix_bits(p), ob = netip_prefix_bits(o);
    so_int min_bits = pb < ob ? pb : ob;
    if (min_bits == 0) return true;
    // Both addresses masked to the shorter length must match.
    netip_prefix pm, om;
    netip_addr_prefix(p.addr, min_bits, &pm);
    netip_addr_prefix(o.addr, min_bits, &om);
    return netip_addr_equal(pm.addr, om.addr);
}

so_string netip_prefix_string(netip_prefix p, so_bytes dst) {
    if (!netip_prefix_is_valid(p)) return so_str("invalid Prefix");
    so_bytes b = append_addr(so_slice(dst, 0, 0), p.addr);
    b = so_append(b, '/');
    b = strconv_append_int(b, netip_prefix_bits(p), 10);
    return so_bytes_string(b);
}
