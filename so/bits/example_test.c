#include "so/bits/bits.h"
#include "so/testing/testing.h"

static void example_counting(testing_t* t) {
    uint8_t x = 0x14;  // 0b00010100

    // Count leading and trailing zero bits.
    testing_want_equal(t, bits_leading_zeros8(x), 3);
    testing_want_equal(t, bits_trailing_zeros8(x), 2);

    // Count the one bits.
    testing_want_equal(t, bits_ones_count8(x), 2);

    // Find the minimum number of bits to represent x.
    testing_want_equal(t, bits_len8(x), 5);
}

static void example_reordering(testing_t* t) {
    // Rotate bits left (a negative count rotates right).
    testing_want_equal(t, bits_rotate_left8(0x81, 1), 0x03);
    testing_want_equal(t, bits_rotate_left8(0x81, -1), 0xC0);

    // Reverse the order of the bits.
    testing_want_equal(t, bits_reverse8(0x01), 0x80);

    // Reverse the order of the bytes (swap endianness).
    testing_want_equal(t, bits_reverse_bytes32(0x11223344), 0x44332211);
}

static void example_arithmetic(testing_t* t) {
    // Add with carry: the carry out reports an overflow.
    uint64_t carry = 0;
    uint64_t sum = bits_add64(UINT64_MAX, 1, 0, &carry);
    testing_want_equal(t, sum, 0);
    testing_want_equal(t, carry, 1);

    // Full multiplication: a 128-bit result as hi and lo halves.
    uint64_t lo = 0;
    uint64_t hi = bits_mul64(UINT64_MAX, 2, &lo);
    testing_want_equal(t, hi, 1);
    testing_want_equal(t, lo, UINT64_MAX - 1);

    // Divide a 128-bit number (hi, lo) by a 64-bit one.
    uint64_t rem = 0;
    uint64_t quo = bits_div64(hi, lo, 2, &rem);
    testing_want_equal(t, quo, UINT64_MAX);
    testing_want_equal(t, rem, 0);
}

static const testing_test tests[] = {
    {"counting", example_counting},
    {"reordering", example_reordering},
    {"arithmetic", example_arithmetic},
};

const testing_suite bits_examples = {"bits_examples", tests, so_countof(tests)};
