// The test runner for all packages.
#include "so/testing/testing.h"

extern const testing_suite binary_tests;
extern const testing_suite binary_examples;
extern const testing_suite builtin_tests;
extern const testing_suite builtin_examples;
extern const testing_suite bufio_reader_tests;
extern const testing_suite bufio_writer_tests;
extern const testing_suite bufio_scanner_tests;
extern const testing_suite bufio_examples;
extern const testing_suite bytes_tests;
extern const testing_suite bytes_buffer_tests;
extern const testing_suite bytes_reader_tests;
extern const testing_suite bytes_examples;
extern const testing_suite cmp_tests;
extern const testing_suite cmp_examples;
extern const testing_suite crand_tests;
extern const testing_suite crand_examples;
extern const testing_suite fmt_tests;
extern const testing_suite fmt_examples;
extern const testing_suite flag_tests;
extern const testing_suite flag_examples;
extern const testing_suite filepath_tests;
extern const testing_suite filepath_examples;
extern const testing_suite hash_tests;
extern const testing_suite hex_tests;
extern const testing_suite hex_examples;
extern const testing_suite hmac_tests;
extern const testing_suite hmac_examples;
extern const testing_suite io_tests;
extern const testing_suite io_examples;
extern const testing_suite json_decoder_tests;
extern const testing_suite json_encoder_tests;
extern const testing_suite json_examples;
extern const testing_suite maps_tests;
extern const testing_suite maps_examples;
extern const testing_suite mem_tests;
extern const testing_suite mem_examples;
extern const testing_suite net_tests;
extern const testing_suite net_examples;
extern const testing_suite net_tcp_tests;
extern const testing_suite net_udp_tests;
extern const testing_suite net_lookup_tests;
extern const testing_suite net_unix_tests;
extern const testing_suite netip_tests;
extern const testing_suite netip_examples;
extern const testing_suite os_tests;
extern const testing_suite os_examples;
extern const testing_suite path_tests;
extern const testing_suite path_examples;
extern const testing_suite rand_tests;
extern const testing_suite rand_examples;
extern const testing_suite sha256_tests;
extern const testing_suite sha256_examples;
extern const testing_suite sha512_tests;
extern const testing_suite sha512_examples;
extern const testing_suite bits_tests;
extern const testing_suite bits_examples;
extern const testing_suite unicode_tests;
extern const testing_suite unicode_examples;
extern const testing_suite slices_tests;
extern const testing_suite slices_sort_tests;
extern const testing_suite slices_examples;
extern const testing_suite slog_tests;
extern const testing_suite slog_examples;
extern const testing_suite strconv_tests;
extern const testing_suite strconv_examples;
extern const testing_suite strings_tests;
extern const testing_suite strings_builder_tests;
extern const testing_suite strings_reader_tests;
extern const testing_suite strings_examples;
extern const testing_suite sync_tests;
extern const testing_suite sync_examples;
extern const testing_suite testing_benchmark_tests;
extern const testing_suite time_tests;
extern const testing_suite time_examples;
extern const testing_suite utf8_tests;
extern const testing_suite utf8_examples;
extern const testing_suite uuid_tests;
extern const testing_suite uuid_examples;

int main(int argc, char** argv) {
    const testing_suite suites[] = {
        binary_tests,
        binary_examples,
        bits_tests,
        bits_examples,
        builtin_tests,
        builtin_examples,
        bufio_reader_tests,
        bufio_writer_tests,
        bufio_scanner_tests,
        bufio_examples,
        bytes_tests,
        bytes_buffer_tests,
        bytes_reader_tests,
        bytes_examples,
        cmp_tests,
        cmp_examples,
        crand_tests,
        crand_examples,
        fmt_tests,
        fmt_examples,
        flag_tests,
        flag_examples,
        filepath_tests,
        filepath_examples,
        hash_tests,
        hex_tests,
        hex_examples,
        hmac_tests,
        hmac_examples,
        io_tests,
        io_examples,
        json_decoder_tests,
        json_encoder_tests,
        json_examples,
        maps_tests,
        maps_examples,
        mem_tests,
        mem_examples,
        netip_tests,
        netip_examples,
#if __STDC_HOSTED__
        net_tests,
        net_examples,
        net_tcp_tests,
        net_udp_tests,
        net_lookup_tests,
        net_unix_tests,
        os_tests,
        os_examples,
        sync_tests,
        sync_examples,
#endif
        path_tests,
        path_examples,
        rand_tests,
        rand_examples,
        sha256_tests,
        sha256_examples,
        sha512_tests,
        sha512_examples,
        slices_tests,
        slices_sort_tests,
        slices_examples,
        slog_tests,
        slog_examples,
        strconv_tests,
        strconv_examples,
        strings_tests,
        strings_builder_tests,
        strings_reader_tests,
        strings_examples,
        testing_benchmark_tests,
        time_tests,
        time_examples,
        unicode_tests,
        unicode_examples,
        utf8_tests,
        utf8_examples,
        uuid_tests,
        uuid_examples,
    };
    return testing_main(argc, argv, suites, so_countof(suites));
}
