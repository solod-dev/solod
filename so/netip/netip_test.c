#include "so/netip/netip.h"
#include "so/testing/testing.h"

// Test vectors come from Go's net/netip (see gen/netip). The zero
// netip_addr is written as the empty string.

typedef struct {
    so_string in;
    bool ok;
    so_string str;
    so_int bit_len, flags;
    so_byte as16[16];
    so_string unmap, next, prev;
} addr_case;
static const addr_case addr_cases[] = {
#include "so/netip/testdata/addr.inc"
};

typedef struct {
    so_string a, b;
    so_int cmp;
} compare_case;
static const compare_case compare_cases[] = {
#include "so/netip/testdata/addr_compare.inc"
};

typedef struct {
    so_string addr;
    so_int bits;
    bool ok;
    so_string str;
} addr_prefix_case;
static const addr_prefix_case addr_prefix_cases[] = {
#include "so/netip/testdata/addr_prefix.inc"
};

typedef struct {
    so_string in;
    bool ok;
    so_string str;
} addr_port_case;
static const addr_port_case addr_port_cases[] = {
#include "so/netip/testdata/addr_port.inc"
};

typedef struct {
    so_string in;
    bool ok;
    so_string str;
    so_int bits;
    so_string masked;
    bool single_ip;
} prefix_case;
static const prefix_case prefix_cases[] = {
#include "so/netip/testdata/prefix.inc"
};

typedef struct {
    so_string prefix, addr;
    bool contains;
} contains_case;
static const contains_case contains_cases[] = {
#include "so/netip/testdata/prefix_contains.inc"
};

typedef struct {
    so_string p, o;
    bool overlaps;
    so_int cmp;
} pair_case;
static const pair_case pair_cases[] = {
#include "so/netip/testdata/prefix_pairs.inc"
};

// addr parses s, or returns the zero netip_addr if s is empty.
static netip_addr addr(so_string s) {
    if (s.len == 0) return (netip_addr){0};
    return netip_must_parse_addr(s);
}

// addr_string formats ip into a buffer of exactly netip_max_addr_len bytes.
static so_string addr_string(so_byte buf[netip_max_addr_len], netip_addr ip) {
    return netip_addr_string(ip, (so_bytes){buf, 0, netip_max_addr_len});
}

static so_int flags(netip_addr ip) {
    bool fs[] = {
        netip_addr_is_loopback(ip),
        netip_addr_is_multicast(ip),
        netip_addr_is_interface_local_multicast(ip),
        netip_addr_is_link_local_multicast(ip),
        netip_addr_is_link_local_unicast(ip),
        netip_addr_is_global_unicast(ip),
        netip_addr_is_private(ip),
        netip_addr_is_unspecified(ip),
        netip_addr_is4_in6(ip),
    };
    so_int f = 0;
    for (so_int i = 0; i < so_countof(fs); i++) {
        if (fs[i]) f |= (so_int)1 << i;
    }
    return f;
}

// The want_*_panic helpers keep setjmp out of the loops that call them, so
// gcc doesn't warn about loop variables clobbered by longjmp.
static void want_parse_addr_panic(testing_t* t, so_string s) {
    testing_want_panic(t, netip_must_parse_addr(s));
}

static void want_parse_addr_port_panic(testing_t* t, so_string s) {
    testing_want_panic(t, netip_must_parse_addr_port(s));
}

static void want_parse_prefix_panic(testing_t* t, so_string s) {
    testing_want_panic(t, netip_must_parse_prefix(s));
}

static void want_addr_string_panic(testing_t* t, netip_addr ip, so_bytes dst) {
    testing_want_panic(t, netip_addr_string(ip, dst));
}

static void test_parse_addr(testing_t* t) {
    so_byte buf[netip_max_addr_len];
    for (so_int i = 0; i < so_countof(addr_cases); i++) {
        testing_row(t, i);
        const addr_case* c = &addr_cases[i];
        netip_addr ip;
        so_error* err = netip_parse_addr(c->in, &ip);
        if (!c->ok) {
            testing_want_equal(t, err, &netip_err_addr);
            testing_want_true(t, netip_addr_equal(ip, (netip_addr){0}));
            want_parse_addr_panic(t, c->in);
            continue;
        }
        testing_want_equal(t, err, NULL);
        testing_want_true(t, netip_addr_is_valid(ip));
        testing_want_equal(t, addr_string(buf, ip), c->str);
        testing_want_equal(t, netip_addr_bit_len(ip), c->bit_len);
        testing_want_equal(t, netip_addr_is4(ip), c->bit_len == 32);
        testing_want_equal(t, netip_addr_is6(ip), c->bit_len == 128);
        testing_want_equal(t, flags(ip), c->flags);
        so_byte b16[16];
        netip_addr_as16(ip, b16);
        testing_want_true(t, memcmp(b16, c->as16, 16) == 0);
        testing_want_equal(t, addr_string(buf, netip_addr_unmap(ip)), c->unmap);
        testing_want_equal(t, addr_string(buf, netip_addr_next(ip)), c->next);
        testing_want_equal(t, addr_string(buf, netip_addr_prev(ip)), c->prev);
        // The string form parses back to the same address.
        testing_want_true(t, netip_addr_equal(netip_must_parse_addr(c->str), ip));
        // Bytes round trip.
        if (netip_addr_is4(ip)) {
            so_byte b4[4];
            netip_addr_as4(ip, b4);
            testing_want_true(t, netip_addr_equal(netip_addr_from4(b4), ip));
        } else {
            testing_want_true(t, netip_addr_equal(netip_addr_from16(b16), ip));
        }
    }
}

static void test_addr_compare(testing_t* t) {
    for (so_int i = 0; i < so_countof(compare_cases); i++) {
        testing_row(t, i);
        const compare_case* c = &compare_cases[i];
        netip_addr a = addr(c->a), b = addr(c->b);
        testing_want_equal(t, netip_addr_compare(a, b), c->cmp);
        testing_want_equal(t, netip_addr_equal(a, b), c->cmp == 0);
    }
}

static void test_addr_prefix(testing_t* t) {
    so_byte buf[netip_max_prefix_len];
    for (so_int i = 0; i < so_countof(addr_prefix_cases); i++) {
        testing_row(t, i);
        const addr_prefix_case* c = &addr_prefix_cases[i];
        netip_prefix p;
        so_error* err = netip_addr_prefix(addr(c->addr), c->bits, &p);
        testing_want_equal(t, err, c->ok ? NULL : &netip_err_addr);
        testing_want_equal(t, netip_prefix_string(p, (so_bytes){buf, 0, so_countof(buf)}), c->str);
    }
}

static void test_addr_bytes(testing_t* t) {
    netip_addr ip4 = netip_addr_from4((so_byte[]){192, 168, 0, 1});
    netip_addr ip6 = netip_addr_from16((so_byte[16]){[0] = 0x20, [1] = 0x01, [15] = 1});
    netip_addr mapped = netip_addr_from16((so_byte[16]){[10] = 0xff, [11] = 0xff, 10, 0, 0, 1});
    testing_want_true(t, netip_addr_equal(ip4, netip_must_parse_addr(so_str("192.168.0.1"))));
    testing_want_true(t, netip_addr_equal(ip6, netip_must_parse_addr(so_str("2001::1"))));
    // An IPv4-mapped address stays IPv6.
    testing_want_true(t, netip_addr_is6(mapped));
    testing_want_true(t, netip_addr_equal(mapped, netip_must_parse_addr(so_str("::ffff:10.0.0.1"))));
    so_byte b4[4];
    netip_addr_as4(mapped, b4);
    testing_want_true(t, memcmp(b4, (so_byte[]){10, 0, 0, 1}, 4) == 0);
    // The zero address is all zeros.
    so_byte b16[16];
    memset(b16, 0xee, sizeof(b16));
    netip_addr_as16((netip_addr){0}, b16);
    testing_want_true(t, memcmp(b16, (so_byte[16]){0}, 16) == 0);
    testing_want_panic(t, netip_addr_as4((netip_addr){0}, b4));
    testing_want_panic(t, netip_addr_as4(ip6, b4));
}

static void test_addr_well_known(testing_t* t) {
    so_byte buf[netip_max_addr_len];
    testing_want_equal(t, addr_string(buf, netip_ipv4_unspecified()), so_str("0.0.0.0"));
    testing_want_equal(t, addr_string(buf, netip_ipv6_unspecified()), so_str("::"));
    testing_want_equal(t, addr_string(buf, netip_ipv6_loopback()), so_str("::1"));
    testing_want_true(t, netip_addr_is4(netip_ipv4_unspecified()));
    testing_want_true(t, netip_addr_is_unspecified(netip_ipv6_unspecified()));
    testing_want_true(t, netip_addr_is_loopback(netip_ipv6_loopback()));
    // The zero address.
    netip_addr zero = {0};
    testing_want_true(t, !netip_addr_is_valid(zero));
    testing_want_equal(t, netip_addr_bit_len(zero), 0);
    testing_want_true(t, !netip_addr_is_unspecified(zero));
    testing_want_equal(t, flags(zero), 0);
    testing_want_equal(t, addr_string(buf, zero), so_str("invalid IP"));
    testing_want_true(t, !netip_addr_is_valid(netip_addr_next(zero)));
    testing_want_true(t, !netip_addr_is_valid(netip_addr_prev(zero)));
}

static void test_max_len(testing_t* t) {
    so_byte buf[netip_max_addr_port_len];
    so_string addrs[] = {
        so_str("1111:2222:3333:4444:5555:6666:7777:8888"),
        so_str("::ffff:255.255.255.255"),
        so_str("255.255.255.255"),
    };
    for (so_int i = 0; i < so_countof(addrs); i++) {
        testing_row(t, i);
        netip_addr ip = netip_must_parse_addr(addrs[i]);
        testing_want_equal(t, netip_addr_string(ip, (so_bytes){buf, 0, netip_max_addr_len}), addrs[i]);
        want_addr_string_panic(t, ip, (so_bytes){buf, 0, addrs[i].len - 1});
    }
    so_string ap = so_str("[1111:2222:3333:4444:5555:6666:7777:8888]:65535");
    testing_want_equal(t, ap.len, netip_max_addr_port_len);
    netip_addr_port p = netip_must_parse_addr_port(ap);
    testing_want_equal(t, netip_addr_port_string(p, (so_bytes){buf, 0, netip_max_addr_port_len}), ap);
    testing_want_panic(t, netip_addr_port_string(p, (so_bytes){buf, 0, netip_max_addr_port_len - 1}));
    so_string ps = so_str("1111:2222:3333:4444:5555:6666:7777:8888/128");
    testing_want_equal(t, ps.len, netip_max_prefix_len);
    netip_prefix pr = netip_must_parse_prefix(ps);
    testing_want_equal(t, netip_prefix_string(pr, (so_bytes){buf, 0, netip_max_prefix_len}), ps);
    testing_want_panic(t, netip_prefix_string(pr, (so_bytes){buf, 0, netip_max_prefix_len - 1}));
}

static void test_parse_addr_port(testing_t* t) {
    so_byte buf[netip_max_addr_port_len];
    for (so_int i = 0; i < so_countof(addr_port_cases); i++) {
        testing_row(t, i);
        const addr_port_case* c = &addr_port_cases[i];
        netip_addr_port p;
        so_error* err = netip_parse_addr_port(c->in, &p);
        if (!c->ok) {
            testing_want_equal(t, err, &netip_err_addr_port);
            testing_want_true(t, netip_addr_port_equal(p, (netip_addr_port){0}));
            want_parse_addr_port_panic(t, c->in);
            continue;
        }
        testing_want_equal(t, err, NULL);
        testing_want_true(t, netip_addr_port_is_valid(p));
        so_string s = netip_addr_port_string(p, (so_bytes){buf, 0, so_countof(buf)});
        testing_want_equal(t, s, c->str);
        testing_want_true(t, netip_addr_port_equal(netip_must_parse_addr_port(s), p));
    }
}

static void test_addr_port(testing_t* t) {
    so_byte buf[netip_max_addr_port_len];
    netip_addr ip4 = netip_must_parse_addr(so_str("10.0.0.1"));
    netip_addr ip6 = netip_must_parse_addr(so_str("::1"));
    netip_addr_port a = {ip4, 80}, b = {ip4, 443}, c = {ip6, 80};
    testing_want_equal(t, netip_addr_port_string(c, (so_bytes){buf, 0, so_countof(buf)}), so_str("[::1]:80"));
    testing_want_equal(t, netip_addr_port_compare(a, b), -1);
    testing_want_equal(t, netip_addr_port_compare(b, a), 1);
    testing_want_equal(t, netip_addr_port_compare(b, c), -1);  // IPv4 first
    testing_want_equal(t, netip_addr_port_compare(a, a), 0);
    testing_want_true(t, netip_addr_port_equal(a, a));
    testing_want_true(t, !netip_addr_port_equal(a, b));
    // Any port is valid, but not the zero address.
    testing_want_true(t, netip_addr_port_is_valid((netip_addr_port){ip4, 0}));
    netip_addr_port zero = {.port = 80};
    testing_want_true(t, !netip_addr_port_is_valid(zero));
    testing_want_equal(t, netip_addr_port_string(zero, (so_bytes){buf, 0, so_countof(buf)}), so_str("invalid AddrPort"));
}

static void test_parse_prefix(testing_t* t) {
    so_byte buf[netip_max_prefix_len];
    for (so_int i = 0; i < so_countof(prefix_cases); i++) {
        testing_row(t, i);
        const prefix_case* c = &prefix_cases[i];
        netip_prefix p;
        so_error* err = netip_parse_prefix(c->in, &p);
        if (!c->ok) {
            testing_want_equal(t, err, &netip_err_prefix);
            testing_want_true(t, netip_prefix_equal(p, (netip_prefix){0}));
            want_parse_prefix_panic(t, c->in);
            continue;
        }
        testing_want_equal(t, err, NULL);
        testing_want_true(t, netip_prefix_is_valid(p));
        testing_want_equal(t, netip_prefix_string(p, (so_bytes){buf, 0, so_countof(buf)}), c->str);
        testing_want_equal(t, netip_prefix_bits(p), c->bits);
        netip_prefix m = netip_prefix_masked(p);
        testing_want_equal(t, netip_prefix_string(m, (so_bytes){buf, 0, so_countof(buf)}), c->masked);
        testing_want_equal(t, netip_prefix_is_single_ip(p), c->single_ip);
        // A prefix contains its own address, masked or not.
        testing_want_true(t, netip_prefix_contains(p, netip_prefix_addr(p)));
        testing_want_true(t, netip_prefix_contains(p, netip_prefix_addr(m)));
    }
}

static void test_prefix_from(testing_t* t) {
    netip_addr ip = netip_must_parse_addr(so_str("1.2.3.4"));
    netip_prefix p = netip_prefix_from(ip, 24);
    testing_want_true(t, netip_prefix_is_valid(p));
    testing_want_equal(t, netip_prefix_bits(p), 24);
    // Host bits are kept.
    testing_want_true(t, netip_addr_equal(netip_prefix_addr(p), ip));
    so_int bad[] = {-1, 33};
    for (so_int i = 0; i < so_countof(bad); i++) {
        testing_row(t, i);
        p = netip_prefix_from(ip, bad[i]);
        testing_want_true(t, !netip_prefix_is_valid(p));
        testing_want_equal(t, netip_prefix_bits(p), -1);
        testing_want_true(t, !netip_prefix_contains(p, ip));
        testing_want_true(t, !netip_prefix_is_valid(netip_prefix_masked(p)));
    }
    testing_want_true(t, !netip_prefix_is_valid(netip_prefix_from((netip_addr){0}, 0)));
    testing_want_true(t, netip_prefix_is_valid(netip_prefix_from(netip_ipv6_loopback(), 128)));
}

static void test_prefix_contains(testing_t* t) {
    for (so_int i = 0; i < so_countof(contains_cases); i++) {
        testing_row(t, i);
        const contains_case* c = &contains_cases[i];
        netip_prefix p = netip_must_parse_prefix(c->prefix);
        testing_want_equal(t, netip_prefix_contains(p, addr(c->addr)), c->contains);
    }
}

static void test_prefix_pairs(testing_t* t) {
    for (so_int i = 0; i < so_countof(pair_cases); i++) {
        testing_row(t, i);
        const pair_case* c = &pair_cases[i];
        netip_prefix p = netip_must_parse_prefix(c->p), o = netip_must_parse_prefix(c->o);
        testing_want_equal(t, netip_prefix_overlaps(p, o), c->overlaps);
        testing_want_equal(t, netip_prefix_compare(p, o), c->cmp);
        testing_want_equal(t, netip_prefix_equal(p, o), c->cmp == 0);
    }
    // Invalid prefixes overlap nothing and sort first.
    netip_prefix any = netip_must_parse_prefix(so_str("0.0.0.0/0"));
    testing_want_true(t, !netip_prefix_overlaps((netip_prefix){0}, any));
    testing_want_true(t, !netip_prefix_overlaps(any, (netip_prefix){0}));
    testing_want_equal(t, netip_prefix_compare((netip_prefix){0}, any), -1);
}

static const testing_test tests[] = {
    {"parse_addr", test_parse_addr},
    {"addr_compare", test_addr_compare},
    {"addr_prefix", test_addr_prefix},
    {"addr_bytes", test_addr_bytes},
    {"addr_well_known", test_addr_well_known},
    {"max_len", test_max_len},
    {"parse_addr_port", test_parse_addr_port},
    {"addr_port", test_addr_port},
    {"parse_prefix", test_parse_prefix},
    {"prefix_from", test_prefix_from},
    {"prefix_contains", test_prefix_contains},
    {"prefix_pairs", test_prefix_pairs},
};

const testing_suite netip_tests = {"netip", tests, so_countof(tests)};
