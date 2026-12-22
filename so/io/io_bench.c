#include "so/bytes/bytes.h"
#include "so/io/io.h"
#include "so/testing/benchmark.h"

static volatile int64_t sink;

enum {
    small_size = 512,
    large_size = 32 << 10,
    read_size = 4 << 10,
    chunk_size = 512,
};

static so_byte src_buf[large_size];
static so_byte dst_buf[large_size];
static so_byte copy_buf[large_size];

static void copy(testing_b* b, so_int size) {
    so_bytes data = {src_buf, size, size};
    bytes_reader src = bytes_new_reader(data);
    bytes_buffer dst = bytes_fixed_buffer((so_bytes){dst_buf, 0, size});
    io_reader r = bytes_reader_as_reader(&src);
    io_writer w = bytes_buffer_as_writer(&dst);
    testing_b_set_bytes(b, size);
    while (testing_b_loop(b)) {
        bytes_reader_reset(&src, data);
        bytes_buffer_reset(&dst);
        int64_t n;
        io_copy(w, r, &n);
        sink = n;
        testing_keep(&dst_buf[0]);
    }
}

static void bench_copy_small(testing_b* b) { copy(b, small_size); }
static void bench_copy_large(testing_b* b) { copy(b, large_size); }

static void bench_copy_buffer(testing_b* b) {
    so_bytes data = {src_buf, large_size, large_size};
    so_bytes buf = so_make_slice(so_bytes, copy_buf);
    bytes_reader src = bytes_new_reader(data);
    bytes_buffer dst = bytes_fixed_buffer((so_bytes){dst_buf, 0, large_size});
    io_reader r = bytes_reader_as_reader(&src);
    io_writer w = bytes_buffer_as_writer(&dst);
    testing_b_set_bytes(b, large_size);
    while (testing_b_loop(b)) {
        bytes_reader_reset(&src, data);
        bytes_buffer_reset(&dst);
        int64_t n;
        io_copy_buffer(w, r, buf, &n);
        sink = n;
        testing_keep(&dst_buf[0]);
    }
}

typedef struct {
    const so_byte* data;
    so_int len;
    so_int chunk;
} chunk_reader;

static so_error* chunk_read(void* self, so_bytes p, so_int* n) {
    chunk_reader* r = self;
    if (r->len == 0) {
        *n = 0;
        return &io_eof;
    }
    so_int m = p.len < r->chunk ? p.len : r->chunk;
    if (m > r->len) m = r->len;
    memcpy(p.data, r->data, (size_t)m);
    r->data += m;
    r->len -= m;
    *n = m;
    return NULL;
}

static void bench_read_full(testing_b* b) {
    so_bytes dst = {dst_buf, read_size, read_size};
    testing_b_set_bytes(b, read_size);
    while (testing_b_loop(b)) {
        chunk_reader cr = {src_buf, read_size, chunk_size};
        io_reader r = {.self = &cr, .read = chunk_read};
        so_int n;
        io_read_full(r, dst, &n);
        sink = n;
        testing_keep(&dst_buf[0]);
    }
}

static const testing_benchmark benchmarks[] = {
    {"copy_small", bench_copy_small},
    {"copy_large", bench_copy_large},
    {"copy_buffer", bench_copy_buffer},
    {"read_full", bench_read_full},
};

const testing_bench_suite io_benchmarks = {"io", benchmarks, so_countof(benchmarks)};
