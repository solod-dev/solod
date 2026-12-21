#include "so/bufio/bufio.h"
#include "so/bytes/bytes.h"
#include "so/strings/strings.h"
#include "so/testing/benchmark.h"

static volatile int64_t sink_int;
static volatile so_string sink_str;

static so_byte data[16 << 10];

static void bench_reader_unbuf(testing_b* b) {
    mem_allocator* a = testing_b_allocator(b);
    bytes_reader src = bytes_new_reader(so_make_slice(so_bytes, data));
    while (testing_b_loop(b)) {
        bytes_reader_reset(&src, so_make_slice(so_bytes, data));
        bytes_buffer dst = bytes_new_buffer(a);
        int64_t n;
        bytes_reader_write_to(&src, bytes_buffer_as_writer(&dst), &n);
        sink_int = n;
        bytes_buffer_free(&dst);
    }
}

static void bench_writer_unbuf(testing_b* b) {
    mem_allocator* a = testing_b_allocator(b);
    bytes_reader r = bytes_new_reader(so_make_slice(so_bytes, data));
    while (testing_b_loop(b)) {
        bytes_reader_reset(&r, so_make_slice(so_bytes, data));
        bytes_buffer dst = bytes_new_buffer(a);
        int64_t n;
        bytes_buffer_read_from(&dst, bytes_reader_as_reader(&r), &n);
        sink_int = n;
        bytes_buffer_free(&dst);
    }
}

static void bench_scanner(testing_b* b) {
    const so_string text = so_str(
        "Lorem ipsum dolor sit amet,\nconsectetur adipiscing elit,\n"
        "sed do eiusmod tempor incididunt ut labore\net dolore magna aliqua.");
    mem_allocator* a = testing_b_allocator(b);
    while (testing_b_loop(b)) {
        strings_reader r = strings_new_reader(text);
        bufio_scanner sc = bufio_new_scanner(a, strings_reader_as_reader(&r));
        while (bufio_scanner_scan(&sc)) {
            sink_str = bufio_scanner_text(&sc);
        }
        if (bufio_scanner_err(&sc) != NULL) so_panic("bufio_bench: scan failed");
        bufio_scanner_free(&sc);
    }
}

static const testing_benchmark benchmarks[] = {
    {"reader_unbuf", bench_reader_unbuf},
    {"writer_unbuf", bench_writer_unbuf},
    {"scanner", bench_scanner},
};

const testing_bench_suite bufio_benchmarks = {"bufio", benchmarks, so_countof(benchmarks)};
