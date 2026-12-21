// The benchmark runner for all packages.
#include "so/testing/benchmark.h"

extern const testing_bench_suite strings_benchmarks;

int main(int argc, char** argv) {
    const testing_bench_suite suites[] = {
        strings_benchmarks,
    };
    return testing_bench_main(argc, argv, suites, so_countof(suites));
}
