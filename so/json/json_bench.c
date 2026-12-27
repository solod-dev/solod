#include "so/bytes/bytes.h"
#include "so/json/json.h"
#include "so/testing/benchmark.h"

static const so_string bench_doc = so_str(
    "{\"id\":12345,\"name\":\"widget\",\"active\":true,\"ratio\":0.75,"
    "\"note\":\"a\\\"b\\tc\",\"tags\":[\"alpha\",\"beta\",\"gamma\"],"
    "\"nested\":{\"x\":1,\"y\":2,\"z\":[10,20,30]},\"missing\":null,\"count\":42}");

static const so_string uni_doc = so_str("\"\\uD83D\\uDE01\"");

static void emit_doc_with(json_encoder* enc) {
    json_encoder_begin_object(enc);
    json_encoder_cstr(enc, "id");
    json_encoder_int(enc, 12345);
    json_encoder_cstr(enc, "name");
    json_encoder_cstr(enc, "widget");
    json_encoder_cstr(enc, "active");
    json_encoder_bool(enc, true);
    json_encoder_cstr(enc, "ratio");
    json_encoder_float(enc, 0.75);
    json_encoder_cstr(enc, "note");
    json_encoder_cstr(enc, "a\"b\tc");
    json_encoder_cstr(enc, "tags");
    json_encoder_begin_array(enc);
    json_encoder_cstr(enc, "alpha");
    json_encoder_cstr(enc, "beta");
    json_encoder_cstr(enc, "gamma");
    json_encoder_end_array(enc);
    json_encoder_cstr(enc, "nested");
    json_encoder_begin_object(enc);
    json_encoder_cstr(enc, "x");
    json_encoder_int(enc, 1);
    json_encoder_cstr(enc, "y");
    json_encoder_int(enc, 2);
    json_encoder_cstr(enc, "z");
    json_encoder_begin_array(enc);
    json_encoder_int(enc, 10);
    json_encoder_int(enc, 20);
    json_encoder_int(enc, 30);
    json_encoder_end_array(enc);
    json_encoder_end_object(enc);
    json_encoder_cstr(enc, "missing");
    json_encoder_null(enc);
    json_encoder_cstr(enc, "count");
    json_encoder_int(enc, 42);
    json_encoder_end_object(enc);
    json_encoder_flush(enc);
}

static void emit_doc(io_writer w) {
    json_encoder enc = json_new_encoder(w);
    emit_doc_with(&enc);
}

static void bench_decode_bytes(testing_b* b) {
    mem_allocator* a = testing_b_allocator(b);
    so_bytes doc = so_string_bytes(bench_doc);
    testing_b_set_bytes(b, doc.len);
    int64_t sink = 0;
    double sink_f = 0.0;
    while (testing_b_loop(b)) {
        json_decoder d = json_bytes_decoder(a, doc);
        while (json_decoder_next(&d)) {
            switch (json_decoder_kind(&d)) {
                case json_kind_string:
                    sink += json_decoder_str(&d).len;
                    break;
                case json_kind_number:
                    sink_f += json_decoder_float(&d);
                    break;
                case json_kind_bool:
                    if (json_decoder_bool(&d)) sink++;
                    break;
                default:
                    break;
            }
        }
        json_decoder_free(&d);
    }
    testing_keep(&sink);
    testing_keep(&sink_f);
}

static void bench_decode_reader(testing_b* b) {
    mem_allocator* a = testing_b_allocator(b);
    so_bytes doc = so_string_bytes(bench_doc);
    testing_b_set_bytes(b, doc.len);
    int64_t sink = 0;
    double sink_f = 0.0;
    while (testing_b_loop(b)) {
        bytes_reader br = bytes_new_reader(doc);
        json_decoder d = json_new_decoder(a, bytes_reader_as_reader(&br));
        while (json_decoder_next(&d)) {
            switch (json_decoder_kind(&d)) {
                case json_kind_string:
                    sink += json_decoder_str(&d).len;
                    break;
                case json_kind_number:
                    sink_f += json_decoder_float(&d);
                    break;
                case json_kind_bool:
                    if (json_decoder_bool(&d)) sink++;
                    break;
                default:
                    break;
            }
        }
        json_decoder_free(&d);
    }
    testing_keep(&sink);
    testing_keep(&sink_f);
}

static void bench_decode_unicode(testing_b* b) {
    mem_allocator* a = testing_b_allocator(b);
    so_bytes doc = so_string_bytes(uni_doc);
    testing_b_set_bytes(b, doc.len);
    int64_t sink = 0;
    while (testing_b_loop(b)) {
        json_decoder d = json_bytes_decoder(a, doc);
        json_decoder_next(&d);
        sink += json_decoder_str(&d).len;
        json_decoder_free(&d);
    }
    testing_keep(&sink);
}

static void bench_encode(testing_b* b) {
    so_byte out[512];
    bytes_buffer buf = bytes_fixed_buffer((so_bytes){out, 0, sizeof(out)});
    emit_doc(bytes_buffer_as_writer(&buf));
    testing_b_set_bytes(b, bytes_buffer_len(&buf));
    int64_t sink = 0;
    while (testing_b_loop(b)) {
        bytes_buffer_reset(&buf);
        emit_doc(bytes_buffer_as_writer(&buf));
        sink += bytes_buffer_len(&buf);
    }
    testing_keep(&sink);
}

static void bench_encode_indent(testing_b* b) {
    so_byte out[1024];
    bytes_buffer buf = bytes_fixed_buffer((so_bytes){out, 0, sizeof(out)});
    json_encoder enc = json_new_encoder_indent(bytes_buffer_as_writer(&buf), so_str("  "));
    emit_doc_with(&enc);
    testing_b_set_bytes(b, bytes_buffer_len(&buf));
    int64_t sink = 0;
    while (testing_b_loop(b)) {
        bytes_buffer_reset(&buf);
        enc = json_new_encoder_indent(bytes_buffer_as_writer(&buf), so_str("  "));
        emit_doc_with(&enc);
        sink += bytes_buffer_len(&buf);
    }
    testing_keep(&sink);
}

static const testing_benchmark benchmarks[] = {
    {"decode_bytes", bench_decode_bytes},
    {"decode_reader", bench_decode_reader},
    {"decode_unicode", bench_decode_unicode},
    {"encode", bench_encode},
    {"encode_indent", bench_encode_indent},
};

const testing_bench_suite json_benchmarks = {"json", benchmarks, so_countof(benchmarks)};
