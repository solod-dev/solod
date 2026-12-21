#include "so/netip/netip.h"
#include "so/testing/benchmark.h"

static volatile so_string sink_str;

#define v4 "192.168.1.1"
#define v6 "fd7a:115c:a1e0:ab12:4843:cd96:626b:430b"
#define v6e "fd7a:115c::626b:430b"
#define v6_v4 "::ffff:192.168.140.255"

// --- Parsing ---

static void parse(testing_b* b, so_string s) {
    while (testing_b_loop(b)) {
        testing_keep(&s);  // hide the constant input from the optimizer
        netip_addr ip;
        netip_parse_addr(s, &ip);
        testing_keep(&ip);
    }
}

static void bench_parse_v4(testing_b* b) { parse(b, so_str(v4)); }
static void bench_parse_v6(testing_b* b) { parse(b, so_str(v6)); }
static void bench_parse_v6e(testing_b* b) { parse(b, so_str(v6e)); }
static void bench_parse_v6_v4(testing_b* b) { parse(b, so_str(v6_v4)); }

// --- Formatting ---

static void format(testing_b* b, so_string s) {
    netip_addr ip = netip_must_parse_addr(s);
    so_byte buf[netip_max_addr_len];
    while (testing_b_loop(b)) {
        testing_keep(&ip);
        sink_str = netip_addr_string(ip, so_make_slice(so_bytes, buf));
    }
}

static void bench_string_v4(testing_b* b) { format(b, so_str(v4)); }
static void bench_string_v6(testing_b* b) { format(b, so_str(v6)); }
static void bench_string_v6e(testing_b* b) { format(b, so_str(v6e)); }
static void bench_string_v6_v4(testing_b* b) { format(b, so_str(v6_v4)); }

static const testing_benchmark benchmarks[] = {
    {"parse_v4", bench_parse_v4},
    {"parse_v6", bench_parse_v6},
    {"parse_v6e", bench_parse_v6e},
    {"parse_v6_v4", bench_parse_v6_v4},
    {"string_v4", bench_string_v4},
    {"string_v6", bench_string_v6},
    {"string_v6e", bench_string_v6e},
    {"string_v6_v4", bench_string_v6_v4},
};

const testing_bench_suite netip_benchmarks = {"netip", benchmarks, so_countof(benchmarks)};
