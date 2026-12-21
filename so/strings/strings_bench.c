#include "so/strings/strings.h"
#include "so/testing/benchmark.h"

static volatile so_int sink_int;
static volatile so_string sink_str;

// --- Strings ---

static void bench_clone(testing_b* b) {
    mem_allocator* a = testing_b_allocator(b);
    so_string str = strings_repeat(&mem_system, so_str("a"), 1024);
    while (testing_b_loop(b)) {
        so_string s = strings_clone(a, str);
        mem_delete_string(a, s);
    }
    mem_delete_string(&mem_system, str);
}

static void bench_compare(testing_b* b) {
    so_string str1 = strings_repeat(&mem_system, so_str("01234567890αβγδεζ"), 64);
    so_string str2 = strings_repeat(&mem_system, so_str("01234567890αβγδεζ"), 64);
    while (testing_b_loop(b)) {
        sink_int = strings_compare(str1, str2);
    }
    mem_delete_string(&mem_system, str1);
    mem_delete_string(&mem_system, str2);
}

static void bench_fields(testing_b* b) {
    so_string str = strings_repeat(&mem_system, so_str("01234567890αβ γδεζ"), 16);
    while (testing_b_loop(b)) {
        strings_seq it = strings_fields_seq(str);
        so_int n = 0;
        while (strings_seq_next(&it, NULL)) n++;
        sink_int = n;
    }
    mem_delete_string(&mem_system, str);
}

// with_tail returns 64 copies of "01234567890αβγδεζ" followed by tail.
static so_string with_tail(so_string tail) {
    strings_builder sb = strings_new_builder(&mem_system);
    for (int i = 0; i < 64; i++) {
        strings_builder_write_string(&sb, so_str("01234567890αβγδεζ"));
    }
    strings_builder_write_string(&sb, tail);
    return strings_builder_take(&sb);
}

static void bench_index(testing_b* b) {
    so_string str = with_tail(so_str("ω"));  // search for the last rune
    while (testing_b_loop(b)) {
        sink_int = strings_index(str, so_str("ω"));
    }
    mem_delete_string(&mem_system, str);
}

static void bench_index_byte(testing_b* b) {
    so_string str = with_tail(so_str("X"));  // search for the last byte
    while (testing_b_loop(b)) {
        sink_int = strings_index_byte(str, 'X');
    }
    mem_delete_string(&mem_system, str);
}

static void bench_repeat(testing_b* b) {
    mem_allocator* a = testing_b_allocator(b);
    while (testing_b_loop(b)) {
        so_string s = strings_repeat(a, so_str("0123456789abcdef"), 64);
        mem_delete_string(a, s);
    }
}

static void bench_replace_all(testing_b* b) {
    mem_allocator* a = testing_b_allocator(b);
    so_string str = strings_repeat(&mem_system, so_str("0123456789abcdef"), 16);
    while (testing_b_loop(b)) {
        so_string s = strings_replace_all(a, str, so_str("a"), so_str("A"));
        mem_delete_string(a, s);
    }
    mem_delete_string(&mem_system, str);
}

static void bench_split(testing_b* b) {
    so_string str = strings_repeat(&mem_system, so_str("01234567890αβγδεζ"), 16);
    while (testing_b_loop(b)) {
        strings_seq it = strings_split_seq(str, so_str("γ"));
        so_int n = 0;
        while (strings_seq_next(&it, NULL)) n++;
        sink_int = n;
    }
    mem_delete_string(&mem_system, str);
}

static void bench_to_upper(testing_b* b) {
    mem_allocator* a = testing_b_allocator(b);
    so_string str = strings_repeat(&mem_system, so_str("01234567890αβγδεζ"), 16);
    while (testing_b_loop(b)) {
        so_string s = strings_to_upper(a, str);
        mem_delete_string(a, s);
    }
    mem_delete_string(&mem_system, str);
}

static void bench_trim(testing_b* b) {
    strings_builder sb = strings_new_builder(&mem_system);
    strings_builder_write_string(&sb, so_str("ηθικλμνξοπρστυφχψω"));
    for (int i = 0; i < 64; i++) {
        strings_builder_write_string(&sb, so_str("01234567890αβγδεζ"));
    }
    strings_builder_write_string(&sb, so_str("ηθικλμνξοπρστυφχψω"));
    so_string str = strings_builder_take(&sb);
    while (testing_b_loop(b)) {
        sink_str = strings_trim(str, so_str("ωψχφυτσρποξνμλκιθη"));
    }
    mem_delete_string(&mem_system, str);
}

static void bench_trim_suffix(testing_b* b) {
    so_string str = strings_repeat(&mem_system, so_str("01234567890αβγδεζ"), 16);
    while (testing_b_loop(b)) {
        sink_str = strings_trim_suffix(str, so_str("01234567890αβγδεζ"));
    }
    mem_delete_string(&mem_system, str);
}

// --- Builder ---

static const so_string some_str = so_str("some string sdljlk jsklj3lkjlk djlkjw");
enum { num_write = 16 };

static void write_b(testing_b* b, bool pre_grow) {
    mem_allocator* a = testing_b_allocator(b);
    so_bytes some_bytes = {(so_byte*)some_str.data, some_str.len, some_str.len};
    while (testing_b_loop(b)) {
        strings_builder sb = strings_new_builder(a);
        if (pre_grow) strings_builder_grow(&sb, some_bytes.len * num_write);
        for (int i = 0; i < num_write; i++) {
            strings_builder_write(&sb, some_bytes);
        }
        sink_str = strings_builder_string(&sb);
        strings_builder_free(&sb);
    }
}

static void write_s(testing_b* b, bool pre_grow) {
    mem_allocator* a = testing_b_allocator(b);
    while (testing_b_loop(b)) {
        strings_builder sb = strings_new_builder(a);
        if (pre_grow) strings_builder_grow(&sb, some_str.len * num_write);
        for (int i = 0; i < num_write; i++) {
            strings_builder_write_string(&sb, some_str);
        }
        sink_str = strings_builder_string(&sb);
        strings_builder_free(&sb);
    }
}

static void bench_write_b_auto_grow(testing_b* b) { write_b(b, false); }
static void bench_write_b_pre_grow(testing_b* b) { write_b(b, true); }
static void bench_write_s_auto_grow(testing_b* b) { write_s(b, false); }
static void bench_write_s_pre_grow(testing_b* b) { write_s(b, true); }

static const testing_benchmark benchmarks[] = {
    {"clone", bench_clone},
    {"compare", bench_compare},
    {"fields", bench_fields},
    {"index", bench_index},
    {"index_byte", bench_index_byte},
    {"repeat", bench_repeat},
    {"replace_all", bench_replace_all},
    {"split", bench_split},
    {"to_upper", bench_to_upper},
    {"trim", bench_trim},
    {"trim_suffix", bench_trim_suffix},
    {"write_b_auto_grow", bench_write_b_auto_grow},
    {"write_b_pre_grow", bench_write_b_pre_grow},
    {"write_s_auto_grow", bench_write_s_auto_grow},
    {"write_s_pre_grow", bench_write_s_pre_grow},
};

const testing_bench_suite strings_benchmarks = {"strings", benchmarks, so_countof(benchmarks)};
