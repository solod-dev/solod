// The benchmark runner for all packages.
#include "so/testing/benchmark.h"

extern const testing_bench_suite binary_benchmarks;
extern const testing_bench_suite bufio_benchmarks;
extern const testing_bench_suite bytes_benchmarks;
extern const testing_bench_suite crand_benchmarks;
extern const testing_bench_suite fmt_benchmarks;
extern const testing_bench_suite hex_benchmarks;
extern const testing_bench_suite hmac_benchmarks;
extern const testing_bench_suite io_benchmarks;
extern const testing_bench_suite json_benchmarks;
extern const testing_bench_suite maps_benchmarks;
extern const testing_bench_suite mem_benchmarks;
extern const testing_bench_suite netip_benchmarks;
extern const testing_bench_suite path_benchmarks;
extern const testing_bench_suite rand_benchmarks;
extern const testing_bench_suite sha256_benchmarks;
extern const testing_bench_suite sha512_benchmarks;
extern const testing_bench_suite slices_benchmarks;
extern const testing_bench_suite slog_benchmarks;
extern const testing_bench_suite strconv_benchmarks;
extern const testing_bench_suite strings_benchmarks;
extern const testing_bench_suite sync_benchmarks;
extern const testing_bench_suite time_benchmarks;
extern const testing_bench_suite utf8_benchmarks;
extern const testing_bench_suite uuid_benchmarks;

int main(int argc, char** argv) {
    const testing_bench_suite suites[] = {
        binary_benchmarks,
        bufio_benchmarks,
        bytes_benchmarks,
        crand_benchmarks,
        fmt_benchmarks,
        hex_benchmarks,
        hmac_benchmarks,
        io_benchmarks,
        json_benchmarks,
        maps_benchmarks,
        mem_benchmarks,
        netip_benchmarks,
        path_benchmarks,
        rand_benchmarks,
        sha256_benchmarks,
        sha512_benchmarks,
        slices_benchmarks,
        slog_benchmarks,
        strconv_benchmarks,
        strings_benchmarks,
        sync_benchmarks,
        time_benchmarks,
        utf8_benchmarks,
        uuid_benchmarks,
    };
    return testing_bench_main(argc, argv, suites, so_countof(suites));
}
