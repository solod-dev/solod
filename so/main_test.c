// The test runner for all packages.
#include "so/testing/testing.h"

extern const testing_suite builtin_tests;
extern const testing_suite bytes_tests;
extern const testing_suite bytes_buffer_tests;
extern const testing_suite bytes_reader_tests;
extern const testing_suite io_tests;
extern const testing_suite mem_tests;
extern const testing_suite bits_tests;
extern const testing_suite unicode_tests;
extern const testing_suite strconv_tests;
extern const testing_suite strings_tests;
extern const testing_suite strings_builder_tests;
extern const testing_suite strings_reader_tests;
extern const testing_suite utf8_tests;

int main(int argc, char** argv) {
    const testing_suite suites[] = {
        bits_tests,
        builtin_tests,
        bytes_tests,
        bytes_buffer_tests,
        bytes_reader_tests,
        io_tests,
        mem_tests,
        strconv_tests,
        strings_tests,
        strings_builder_tests,
        strings_reader_tests,
        unicode_tests,
        utf8_tests,
    };
    return testing_main(argc, argv, suites, so_countof(suites));
}
