#include "so/bits/bits.h"
#include "so/testing/testing.h"

// Test vectors come from Go's math/bits (see gen/bits). The so_uint
// functions are checked against the rows of the matching width.

static const bool word32 = bits_uint_size == 32;
static const bool word64 = bits_uint_size == 64;

typedef struct {
    uint8_t x;
    so_int leading, trailing, ones, len;
    uint8_t reverse;
} unary8_case;
static const unary8_case unary8_cases[] = {
#include "so/bits/testdata/unary8.inc"
};

typedef struct {
    uint16_t x;
    so_int leading, trailing, ones, len;
    uint16_t reverse, reverse_bytes;
} unary16_case;
static const unary16_case unary16_cases[] = {
#include "so/bits/testdata/unary16.inc"
};

typedef struct {
    uint32_t x;
    so_int leading, trailing, ones, len;
    uint32_t reverse, reverse_bytes;
} unary32_case;
static const unary32_case unary32_cases[] = {
#include "so/bits/testdata/unary32.inc"
};

typedef struct {
    uint64_t x;
    so_int leading, trailing, ones, len;
    uint64_t reverse, reverse_bytes;
} unary64_case;
static const unary64_case unary64_cases[] = {
#include "so/bits/testdata/unary64.inc"
};

static void test_unary8(testing_t* t) {
    for (so_int i = 0; i < so_countof(unary8_cases); i++) {
        testing_row(t, i);
        const unary8_case* c = &unary8_cases[i];
        testing_want_equal(t, bits_leading_zeros8(c->x), c->leading);
        testing_want_equal(t, bits_trailing_zeros8(c->x), c->trailing);
        testing_want_equal(t, bits_ones_count8(c->x), c->ones);
        testing_want_equal(t, bits_len8(c->x), c->len);
        testing_want_equal(t, bits_reverse8(c->x), c->reverse);
    }
}

static void test_unary16(testing_t* t) {
    for (so_int i = 0; i < so_countof(unary16_cases); i++) {
        testing_row(t, i);
        const unary16_case* c = &unary16_cases[i];
        testing_want_equal(t, bits_leading_zeros16(c->x), c->leading);
        testing_want_equal(t, bits_trailing_zeros16(c->x), c->trailing);
        testing_want_equal(t, bits_ones_count16(c->x), c->ones);
        testing_want_equal(t, bits_len16(c->x), c->len);
        testing_want_equal(t, bits_reverse16(c->x), c->reverse);
        testing_want_equal(t, bits_reverse_bytes16(c->x), c->reverse_bytes);
    }
}

static void test_unary32(testing_t* t) {
    for (so_int i = 0; i < so_countof(unary32_cases); i++) {
        testing_row(t, i);
        const unary32_case* c = &unary32_cases[i];
        testing_want_equal(t, bits_leading_zeros32(c->x), c->leading);
        testing_want_equal(t, bits_trailing_zeros32(c->x), c->trailing);
        testing_want_equal(t, bits_ones_count32(c->x), c->ones);
        testing_want_equal(t, bits_len32(c->x), c->len);
        testing_want_equal(t, bits_reverse32(c->x), c->reverse);
        testing_want_equal(t, bits_reverse_bytes32(c->x), c->reverse_bytes);
        if (word32) {
            testing_want_equal(t, bits_leading_zeros(c->x), c->leading);
            testing_want_equal(t, bits_trailing_zeros(c->x), c->trailing);
            testing_want_equal(t, bits_ones_count(c->x), c->ones);
            testing_want_equal(t, bits_len(c->x), c->len);
            testing_want_equal(t, bits_reverse(c->x), (so_uint)c->reverse);
            testing_want_equal(t, bits_reverse_bytes(c->x), (so_uint)c->reverse_bytes);
        }
    }
}

static void test_unary64(testing_t* t) {
    for (so_int i = 0; i < so_countof(unary64_cases); i++) {
        testing_row(t, i);
        const unary64_case* c = &unary64_cases[i];
        testing_want_equal(t, bits_leading_zeros64(c->x), c->leading);
        testing_want_equal(t, bits_trailing_zeros64(c->x), c->trailing);
        testing_want_equal(t, bits_ones_count64(c->x), c->ones);
        testing_want_equal(t, bits_len64(c->x), c->len);
        testing_want_equal(t, bits_reverse64(c->x), c->reverse);
        testing_want_equal(t, bits_reverse_bytes64(c->x), c->reverse_bytes);
        if (word64) {
            so_uint x = (so_uint)c->x;
            testing_want_equal(t, bits_leading_zeros(x), c->leading);
            testing_want_equal(t, bits_trailing_zeros(x), c->trailing);
            testing_want_equal(t, bits_ones_count(x), c->ones);
            testing_want_equal(t, bits_len(x), c->len);
            testing_want_equal(t, bits_reverse(x), (so_uint)c->reverse);
            testing_want_equal(t, bits_reverse_bytes(x), (so_uint)c->reverse_bytes);
        }
    }
}

typedef struct {
    uint8_t x;
    so_int k;
    uint8_t want;
} rotate8_case;
static const rotate8_case rotate8_cases[] = {
#include "so/bits/testdata/rotate8.inc"
};

typedef struct {
    uint16_t x;
    so_int k;
    uint16_t want;
} rotate16_case;
static const rotate16_case rotate16_cases[] = {
#include "so/bits/testdata/rotate16.inc"
};

typedef struct {
    uint32_t x;
    so_int k;
    uint32_t want;
} rotate32_case;
static const rotate32_case rotate32_cases[] = {
#include "so/bits/testdata/rotate32.inc"
};

typedef struct {
    uint64_t x;
    so_int k;
    uint64_t want;
} rotate64_case;
static const rotate64_case rotate64_cases[] = {
#include "so/bits/testdata/rotate64.inc"
};

static void test_rotate_left(testing_t* t) {
    for (so_int i = 0; i < so_countof(rotate8_cases); i++) {
        testing_row(t, i);
        const rotate8_case* c = &rotate8_cases[i];
        testing_want_equal(t, bits_rotate_left8(c->x, c->k), c->want);
    }
    for (so_int i = 0; i < so_countof(rotate16_cases); i++) {
        testing_row(t, i);
        const rotate16_case* c = &rotate16_cases[i];
        testing_want_equal(t, bits_rotate_left16(c->x, c->k), c->want);
    }
    for (so_int i = 0; i < so_countof(rotate32_cases); i++) {
        testing_row(t, i);
        const rotate32_case* c = &rotate32_cases[i];
        testing_want_equal(t, bits_rotate_left32(c->x, c->k), c->want);
        if (word32) testing_want_equal(t, bits_rotate_left(c->x, c->k), (so_uint)c->want);
    }
    for (so_int i = 0; i < so_countof(rotate64_cases); i++) {
        testing_row(t, i);
        const rotate64_case* c = &rotate64_cases[i];
        testing_want_equal(t, bits_rotate_left64(c->x, c->k), c->want);
        if (word64) testing_want_equal(t, bits_rotate_left((so_uint)c->x, c->k), (so_uint)c->want);
    }
}

typedef struct {
    uint32_t x, y, c, sum, carry, diff, borrow;
} add_sub32_case;
static const add_sub32_case add_sub32_cases[] = {
#include "so/bits/testdata/add_sub32.inc"
};

typedef struct {
    uint64_t x, y, c, sum, carry, diff, borrow;
} add_sub64_case;
static const add_sub64_case add_sub64_cases[] = {
#include "so/bits/testdata/add_sub64.inc"
};

static void test_add_sub(testing_t* t) {
    for (so_int i = 0; i < so_countof(add_sub32_cases); i++) {
        testing_row(t, i);
        const add_sub32_case* c = &add_sub32_cases[i];
        uint32_t out;
        testing_want_equal(t, bits_add32(c->x, c->y, c->c, &out), c->sum);
        testing_want_equal(t, out, c->carry);
        testing_want_equal(t, bits_sub32(c->x, c->y, c->c, &out), c->diff);
        testing_want_equal(t, out, c->borrow);
        if (word32) {
            so_uint w;
            testing_want_equal(t, bits_add(c->x, c->y, c->c, &w), (so_uint)c->sum);
            testing_want_equal(t, w, (so_uint)c->carry);
            testing_want_equal(t, bits_sub(c->x, c->y, c->c, &w), (so_uint)c->diff);
            testing_want_equal(t, w, (so_uint)c->borrow);
        }
    }
    for (so_int i = 0; i < so_countof(add_sub64_cases); i++) {
        testing_row(t, i);
        const add_sub64_case* c = &add_sub64_cases[i];
        uint64_t out;
        testing_want_equal(t, bits_add64(c->x, c->y, c->c, &out), c->sum);
        testing_want_equal(t, out, c->carry);
        testing_want_equal(t, bits_sub64(c->x, c->y, c->c, &out), c->diff);
        testing_want_equal(t, out, c->borrow);
        if (word64) {
            so_uint w;
            testing_want_equal(t, bits_add((so_uint)c->x, (so_uint)c->y, (so_uint)c->c, &w), (so_uint)c->sum);
            testing_want_equal(t, w, (so_uint)c->carry);
            testing_want_equal(t, bits_sub((so_uint)c->x, (so_uint)c->y, (so_uint)c->c, &w), (so_uint)c->diff);
            testing_want_equal(t, w, (so_uint)c->borrow);
        }
    }
    testing_row(t, -1);
    testing_want_equal(t, bits_add64(1, 2, 0, NULL), 3);
    testing_want_equal(t, bits_sub64(1, 2, 0, NULL), UINT64_MAX);
}

typedef struct {
    uint32_t x, y, hi, lo;
} mul32_case;
static const mul32_case mul32_cases[] = {
#include "so/bits/testdata/mul32.inc"
};

typedef struct {
    uint64_t x, y, hi, lo;
} mul64_case;
static const mul64_case mul64_cases[] = {
#include "so/bits/testdata/mul64.inc"
};

static void test_mul(testing_t* t) {
    for (so_int i = 0; i < so_countof(mul32_cases); i++) {
        testing_row(t, i);
        const mul32_case* c = &mul32_cases[i];
        uint32_t lo;
        testing_want_equal(t, bits_mul32(c->x, c->y, &lo), c->hi);
        testing_want_equal(t, lo, c->lo);
        if (word32) {
            so_uint w;
            testing_want_equal(t, bits_mul(c->x, c->y, &w), (so_uint)c->hi);
            testing_want_equal(t, w, (so_uint)c->lo);
        }
    }
    for (so_int i = 0; i < so_countof(mul64_cases); i++) {
        testing_row(t, i);
        const mul64_case* c = &mul64_cases[i];
        uint64_t lo;
        testing_want_equal(t, bits_mul64(c->x, c->y, &lo), c->hi);
        testing_want_equal(t, lo, c->lo);
        if (word64) {
            so_uint w;
            testing_want_equal(t, bits_mul((so_uint)c->x, (so_uint)c->y, &w), (so_uint)c->hi);
            testing_want_equal(t, w, (so_uint)c->lo);
        }
    }
    testing_row(t, -1);
    testing_want_equal(t, bits_mul64(UINT64_MAX, 2, NULL), 1);
}

typedef struct {
    uint32_t hi, lo, y, quo, rem;
} div32_case;
static const div32_case div32_cases[] = {
#include "so/bits/testdata/div32.inc"
};

typedef struct {
    uint64_t hi, lo, y, quo, rem;
} div64_case;
static const div64_case div64_cases[] = {
#include "so/bits/testdata/div64.inc"
};

static void test_div(testing_t* t) {
    for (so_int i = 0; i < so_countof(div32_cases); i++) {
        testing_row(t, i);
        const div32_case* c = &div32_cases[i];
        uint32_t rem;
        testing_want_equal(t, bits_div32(c->hi, c->lo, c->y, &rem), c->quo);
        testing_want_equal(t, rem, c->rem);
        if (word32) {
            so_uint w;
            testing_want_equal(t, bits_div(c->hi, c->lo, c->y, &w), (so_uint)c->quo);
            testing_want_equal(t, w, (so_uint)c->rem);
        }
    }
    for (so_int i = 0; i < so_countof(div64_cases); i++) {
        testing_row(t, i);
        const div64_case* c = &div64_cases[i];
        uint64_t rem;
        testing_want_equal(t, bits_div64(c->hi, c->lo, c->y, &rem), c->quo);
        testing_want_equal(t, rem, c->rem);
        if (word64) {
            so_uint w;
            testing_want_equal(t, bits_div((so_uint)c->hi, (so_uint)c->lo, (so_uint)c->y, &w), (so_uint)c->quo);
            testing_want_equal(t, w, (so_uint)c->rem);
        }
    }
    testing_row(t, -1);
    testing_want_equal(t, bits_div64(0, 7, 2, NULL), 3);
}

static void test_div_panic(testing_t* t) {
    testing_want_panic(t, bits_div(1, 0, 1, NULL));
    testing_want_panic(t, bits_div32(1, 0, 1, NULL));
    testing_want_panic(t, bits_div64(1, 0, 1, NULL));
    testing_want_panic(t, bits_div(1, 1, 0, NULL));
    testing_want_panic(t, bits_div32(1, 1, 0, NULL));
    testing_want_panic(t, bits_div64(1, 1, 0, NULL));
    testing_want_panic(t, bits_rem(1, 1, 0));
    testing_want_panic(t, bits_rem32(1, 1, 0));
    testing_want_panic(t, bits_rem64(1, 1, 0));
}

typedef struct {
    uint32_t hi, lo, y, rem;
} rem32_case;
static const rem32_case rem32_cases[] = {
#include "so/bits/testdata/rem32.inc"
};

typedef struct {
    uint64_t hi, lo, y, rem;
} rem64_case;
static const rem64_case rem64_cases[] = {
#include "so/bits/testdata/rem64.inc"
};

static void test_rem(testing_t* t) {
    for (so_int i = 0; i < so_countof(rem32_cases); i++) {
        testing_row(t, i);
        const rem32_case* c = &rem32_cases[i];
        testing_want_equal(t, bits_rem32(c->hi, c->lo, c->y), c->rem);
        if (word32) testing_want_equal(t, bits_rem(c->hi, c->lo, c->y), (so_uint)c->rem);
    }
    for (so_int i = 0; i < so_countof(rem64_cases); i++) {
        testing_row(t, i);
        const rem64_case* c = &rem64_cases[i];
        testing_want_equal(t, bits_rem64(c->hi, c->lo, c->y), c->rem);
        if (word64) testing_want_equal(t, bits_rem((so_uint)c->hi, (so_uint)c->lo, (so_uint)c->y), (so_uint)c->rem);
    }
}

static void test_uint_size(testing_t* t) {
    testing_want_equal(t, bits_uint_size, (int)(sizeof(so_uint) * 8));
    testing_want_true(t, word32 || word64);
}

static const testing_test tests[] = {
    {"uint_size", test_uint_size},
    {"unary8", test_unary8},
    {"unary16", test_unary16},
    {"unary32", test_unary32},
    {"unary64", test_unary64},
    {"rotate_left", test_rotate_left},
    {"add_sub", test_add_sub},
    {"mul", test_mul},
    {"div", test_div},
    {"div_panic", test_div_panic},
    {"rem", test_rem},
};

const testing_suite bits_tests = {"bits", tests, so_countof(tests)};
