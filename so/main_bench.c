// The benchmark runner for all packages.
#include "so/testing/benchmark.h"

extern const testing_bench_suite bytes_benchmarks;
extern const testing_bench_suite netip_benchmarks;
extern const testing_bench_suite strconv_benchmarks;
extern const testing_bench_suite strings_benchmarks;

int main(int argc, char** argv) {
    const testing_bench_suite suites[] = {
        bytes_benchmarks,
        netip_benchmarks,
        strconv_benchmarks,
        strings_benchmarks,
    };
    return testing_bench_main(argc, argv, suites, so_countof(suites));
}
