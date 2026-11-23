#include "so/testing/testing.h"
#include "so/utf8/utf8.h"

// Test vectors come from Go's unicode/utf8 (see gen/utf8).

typedef struct {
    so_string in;
    so_rune r;
    so_int size;
} decode_case;
static const decode_case decode_cases[] = {
#include "so/utf8/testdata/decode.inc"
};
static const decode_case decode_last_cases[] = {
#include "so/utf8/testdata/decode_last.inc"
};

typedef struct {
    so_string in;
    bool want;
} string_bool_case;
static const string_bool_case full_rune_cases[] = {
#include "so/utf8/testdata/full_rune.inc"
};
static const string_bool_case valid_cases[] = {
#include "so/utf8/testdata/valid.inc"
};

typedef struct {
    so_string in;
    so_int want;
} count_case;
static const count_case count_cases[] = {
#include "so/utf8/testdata/rune_count.inc"
};

typedef struct {
    so_rune r;
    so_string want;
} encode_case;
static const encode_case encode_cases[] = {
#include "so/utf8/testdata/encode.inc"
};

typedef struct {
    so_rune r;
    so_int want;
} rune_len_case;
static const rune_len_case rune_len_cases[] = {
#include "so/utf8/testdata/rune_len.inc"
};

typedef struct {
    so_rune r;
    bool want;
} valid_rune_case;
static const valid_rune_case valid_rune_cases[] = {
#include "so/utf8/testdata/valid_rune.inc"
};

typedef struct {
    so_byte b;
    bool want;
} rune_start_case;
static const rune_start_case rune_start_cases[] = {
#include "so/utf8/testdata/rune_start.inc"
};

static void test_decode_rune(testing_t* t) {
    for (so_int i = 0; i < so_countof(decode_cases); i++) {
        testing_row(t, i);
        const decode_case* c = &decode_cases[i];
        so_int size;
        testing_want_equal(t, utf8_decode_rune_in_string(c->in, &size), c->r);
        testing_want_equal(t, size, c->size);
    }
    testing_row(t, -1);
    testing_want_equal(t, utf8_decode_rune_in_string(so_str("ab"), NULL), 'a');
}

static void test_decode_last_rune(testing_t* t) {
    for (so_int i = 0; i < so_countof(decode_last_cases); i++) {
        testing_row(t, i);
        const decode_case* c = &decode_last_cases[i];
        so_int size;
        testing_want_equal(t, utf8_decode_last_rune_in_string(c->in, &size), c->r);
        testing_want_equal(t, size, c->size);
    }
}

static void test_full_rune(testing_t* t) {
    for (so_int i = 0; i < so_countof(full_rune_cases); i++) {
        testing_row(t, i);
        const string_bool_case* c = &full_rune_cases[i];
        testing_want_equal(t, utf8_full_rune_in_string(c->in), c->want);
    }
}

static void test_valid(testing_t* t) {
    for (so_int i = 0; i < so_countof(valid_cases); i++) {
        testing_row(t, i);
        const string_bool_case* c = &valid_cases[i];
        testing_want_equal(t, utf8_valid_string(c->in), c->want);
    }
}

static void test_rune_count(testing_t* t) {
    for (so_int i = 0; i < so_countof(count_cases); i++) {
        testing_row(t, i);
        const count_case* c = &count_cases[i];
        testing_want_equal(t, utf8_rune_count_in_string(c->in), c->want);
    }
}

// The []byte variants wrap the string ones, so a few cases suffice.
static void test_bytes(testing_t* t) {
    so_byte buf[] = {'a', 0xE4, 0xB8, 0x96, 0xFF};  // "a世\xff"
    so_bytes p = so_slice_from_array(so_bytes, buf);
    so_int size;
    testing_want_equal(t, utf8_decode_rune(so_slice(p, 1, 5), &size), 0x4E16);
    testing_want_equal(t, size, 3);
    testing_want_equal(t, utf8_decode_last_rune(so_slice(p, 0, 4), &size), 0x4E16);
    testing_want_equal(t, size, 3);
    testing_want_true(t, utf8_full_rune(so_slice(p, 1, 4)));
    testing_want_true(t, !utf8_full_rune(so_slice(p, 1, 3)));
    testing_want_equal(t, utf8_rune_count(p), 3);
    testing_want_true(t, utf8_valid(so_slice(p, 0, 4)));
    testing_want_true(t, !utf8_valid(p));
}

static void test_encode_rune(testing_t* t) {
    for (so_int i = 0; i < so_countof(encode_cases); i++) {
        testing_row(t, i);
        const encode_case* c = &encode_cases[i];
        so_byte buf[utf8_utf_max];
        so_bytes p = so_slice_from_array(so_bytes, buf);
        so_int n = utf8_encode_rune(p, c->r);
        testing_want_equal(t, so_string_from_bytes(so_slice(p, 0, n)), c->want);
    }
}

static void test_encode_rune_short(testing_t* t) {
    so_byte buf[2];
    so_bytes p = so_slice_from_array(so_bytes, buf);
    testing_want_equal(t, utf8_encode_rune(p, 0x7ff), 2);
    testing_want_panic(t, utf8_encode_rune(p, 0x800));
}

static void test_append_rune(testing_t* t) {
    for (so_int i = 0; i < so_countof(encode_cases); i++) {
        testing_row(t, i);
        const encode_case* c = &encode_cases[i];
        so_byte buf[8] = "x";
        so_bytes p = {buf, 1, so_countof(buf)};
        p = utf8_append_rune(p, c->r);
        testing_want_equal(t, so_string_from_bytes(so_slice(p, 1, p.len)), c->want);
        testing_want_equal(t, buf[0], 'x');
    }
    testing_row(t, -1);
    so_byte buf[3];
    so_bytes p = {buf, 0, so_countof(buf)};
    p = utf8_append_rune(p, 0x800);
    testing_want_equal(t, p.len, 3);
    testing_want_panic(t, utf8_append_rune(p, 'a'));
}

static void test_rune_len(testing_t* t) {
    for (so_int i = 0; i < so_countof(rune_len_cases); i++) {
        testing_row(t, i);
        testing_want_equal(t, utf8_rune_len(rune_len_cases[i].r), rune_len_cases[i].want);
    }
}

static void test_valid_rune(testing_t* t) {
    for (so_int i = 0; i < so_countof(valid_rune_cases); i++) {
        testing_row(t, i);
        testing_want_equal(t, utf8_valid_rune(valid_rune_cases[i].r), valid_rune_cases[i].want);
    }
}

static void test_rune_start(testing_t* t) {
    for (so_int i = 0; i < so_countof(rune_start_cases); i++) {
        testing_row(t, i);
        testing_want_equal(t, utf8_rune_start(rune_start_cases[i].b), rune_start_cases[i].want);
    }
}

// test_round_trip encodes every valid rune and decodes it back.
static void test_round_trip(testing_t* t) {
    for (so_rune r = 0; r <= utf8_max_rune; r++) {
        if (!utf8_valid_rune(r)) continue;
        so_byte buf[utf8_utf_max];
        so_bytes p = so_slice_from_array(so_bytes, buf);
        so_int n = utf8_encode_rune(p, r);
        so_int size;
        so_rune got = utf8_decode_rune_in_string(so_string_from_bytes(so_slice(p, 0, n)), &size);
        if (got != r || size != n || n != utf8_rune_len(r)) {
            testing_want_equal(t, got, r);
            testing_want_equal(t, size, n);
            return;
        }
    }
}

static const testing_test tests[] = {
    {"decode_rune", test_decode_rune},
    {"decode_last_rune", test_decode_last_rune},
    {"full_rune", test_full_rune},
    {"valid", test_valid},
    {"rune_count", test_rune_count},
    {"bytes", test_bytes},
    {"encode_rune", test_encode_rune},
    {"encode_rune_short", test_encode_rune_short},
    {"append_rune", test_append_rune},
    {"rune_len", test_rune_len},
    {"valid_rune", test_valid_rune},
    {"rune_start", test_rune_start},
    {"round_trip", test_round_trip},
};

const testing_suite utf8_tests = {"utf8", tests, so_countof(tests)};
