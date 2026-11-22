// Copyright 2017 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Package bits implements bit counting and manipulation functions for the
// unsigned integer types. Ported from Go's math/bits.
//
// Functions with two results in Go (add, sub, mul, div) return the first
// one and store the second in an out-param, which may be NULL.
#pragma once

#include "so/builtin/builtin.h"

// bits_uint_size is the size of so_uint in bits.
enum { bits_uint_size = (int)(sizeof(so_uint) * 8) };

// --- Leading zeros ---

// bits_leading_zeros64 returns the number of leading zero bits in x;
// the result is 64 for x == 0.
static inline so_int bits_leading_zeros64(uint64_t x) {
    return x == 0 ? 64 : __builtin_clzll(x);
}

// bits_leading_zeros32 returns the number of leading zero bits in x;
// the result is 32 for x == 0.
static inline so_int bits_leading_zeros32(uint32_t x) {
    return x == 0 ? 32 : __builtin_clz(x);
}

// bits_leading_zeros16 returns the number of leading zero bits in x;
// the result is 16 for x == 0.
static inline so_int bits_leading_zeros16(uint16_t x) {
    return bits_leading_zeros32(x) - 16;
}

// bits_leading_zeros8 returns the number of leading zero bits in x;
// the result is 8 for x == 0.
static inline so_int bits_leading_zeros8(uint8_t x) {
    return bits_leading_zeros32(x) - 24;
}

// bits_leading_zeros returns the number of leading zero bits in x;
// the result is bits_uint_size for x == 0.
static inline so_int bits_leading_zeros(so_uint x) {
    if (bits_uint_size == 32) return bits_leading_zeros32((uint32_t)x);
    return bits_leading_zeros64((uint64_t)x);
}

// --- Trailing zeros ---

// bits_trailing_zeros64 returns the number of trailing zero bits in x;
// the result is 64 for x == 0.
static inline so_int bits_trailing_zeros64(uint64_t x) {
    return x == 0 ? 64 : __builtin_ctzll(x);
}

// bits_trailing_zeros32 returns the number of trailing zero bits in x;
// the result is 32 for x == 0.
static inline so_int bits_trailing_zeros32(uint32_t x) {
    return x == 0 ? 32 : __builtin_ctz(x);
}

// bits_trailing_zeros16 returns the number of trailing zero bits in x;
// the result is 16 for x == 0.
static inline so_int bits_trailing_zeros16(uint16_t x) {
    return x == 0 ? 16 : __builtin_ctz(x);
}

// bits_trailing_zeros8 returns the number of trailing zero bits in x;
// the result is 8 for x == 0.
static inline so_int bits_trailing_zeros8(uint8_t x) {
    return x == 0 ? 8 : __builtin_ctz(x);
}

// bits_trailing_zeros returns the number of trailing zero bits in x;
// the result is bits_uint_size for x == 0.
static inline so_int bits_trailing_zeros(so_uint x) {
    if (bits_uint_size == 32) return bits_trailing_zeros32((uint32_t)x);
    return bits_trailing_zeros64((uint64_t)x);
}

// --- Ones count ---

// bits_ones_count64 returns the number of one bits ("population count") in x.
static inline so_int bits_ones_count64(uint64_t x) {
    return __builtin_popcountll(x);
}

// bits_ones_count32 returns the number of one bits ("population count") in x.
static inline so_int bits_ones_count32(uint32_t x) {
    return __builtin_popcount(x);
}

// bits_ones_count16 returns the number of one bits ("population count") in x.
static inline so_int bits_ones_count16(uint16_t x) {
    return __builtin_popcount(x);
}

// bits_ones_count8 returns the number of one bits ("population count") in x.
static inline so_int bits_ones_count8(uint8_t x) {
    return __builtin_popcount(x);
}

// bits_ones_count returns the number of one bits ("population count") in x.
static inline so_int bits_ones_count(so_uint x) {
    if (bits_uint_size == 32) return bits_ones_count32((uint32_t)x);
    return bits_ones_count64((uint64_t)x);
}

// --- Rotate left ---

// C does not define a shift by the full width, so the right shift count is
// masked: a count of n becomes 0, and x | x gives x again.

// bits_rotate_left64 returns the value of x rotated left by (k mod 64) bits.
// To rotate x right by k bits, call bits_rotate_left64(x, -k).
//
// This function's execution time does not depend on the inputs.
static inline uint64_t bits_rotate_left64(uint64_t x, so_int k) {
    unsigned s = (unsigned)k & 63;
    return x << s | x >> ((64 - s) & 63);
}

// bits_rotate_left32 returns the value of x rotated left by (k mod 32) bits.
// To rotate x right by k bits, call bits_rotate_left32(x, -k).
//
// This function's execution time does not depend on the inputs.
static inline uint32_t bits_rotate_left32(uint32_t x, so_int k) {
    unsigned s = (unsigned)k & 31;
    return x << s | x >> ((32 - s) & 31);
}

// bits_rotate_left16 returns the value of x rotated left by (k mod 16) bits.
// To rotate x right by k bits, call bits_rotate_left16(x, -k).
//
// This function's execution time does not depend on the inputs.
static inline uint16_t bits_rotate_left16(uint16_t x, so_int k) {
    unsigned s = (unsigned)k & 15;
    return (uint16_t)((unsigned)x << s | (unsigned)x >> ((16 - s) & 15));
}

// bits_rotate_left8 returns the value of x rotated left by (k mod 8) bits.
// To rotate x right by k bits, call bits_rotate_left8(x, -k).
//
// This function's execution time does not depend on the inputs.
static inline uint8_t bits_rotate_left8(uint8_t x, so_int k) {
    unsigned s = (unsigned)k & 7;
    return (uint8_t)((unsigned)x << s | (unsigned)x >> ((8 - s) & 7));
}

// bits_rotate_left returns the value of x rotated left by (k mod bits_uint_size) bits.
// To rotate x right by k bits, call bits_rotate_left(x, -k).
//
// This function's execution time does not depend on the inputs.
static inline so_uint bits_rotate_left(so_uint x, so_int k) {
    if (bits_uint_size == 32) return bits_rotate_left32((uint32_t)x, k);
    return (so_uint)bits_rotate_left64((uint64_t)x, k);
}

// --- Reverse bytes ---

// bits_reverse_bytes64 returns the value of x with its bytes in reversed order.
//
// This function's execution time does not depend on the inputs.
static inline uint64_t bits_reverse_bytes64(uint64_t x) {
    return __builtin_bswap64(x);
}

// bits_reverse_bytes32 returns the value of x with its bytes in reversed order.
//
// This function's execution time does not depend on the inputs.
static inline uint32_t bits_reverse_bytes32(uint32_t x) {
    return __builtin_bswap32(x);
}

// bits_reverse_bytes16 returns the value of x with its bytes in reversed order.
//
// This function's execution time does not depend on the inputs.
static inline uint16_t bits_reverse_bytes16(uint16_t x) {
    return __builtin_bswap16(x);
}

// bits_reverse_bytes returns the value of x with its bytes in reversed order.
//
// This function's execution time does not depend on the inputs.
static inline so_uint bits_reverse_bytes(so_uint x) {
    if (bits_uint_size == 32) return bits_reverse_bytes32((uint32_t)x);
    return (so_uint)bits_reverse_bytes64((uint64_t)x);
}

// --- Reverse ---

// bits_reverse64 returns the value of x with its bits in reversed order.
static inline uint64_t bits_reverse64(uint64_t x) {
    // Swap adjacent bits, then bit pairs, then nibbles, then the bytes.
    x = (x >> 1 & 0x5555555555555555) | (x & 0x5555555555555555) << 1;
    x = (x >> 2 & 0x3333333333333333) | (x & 0x3333333333333333) << 2;
    x = (x >> 4 & 0x0F0F0F0F0F0F0F0F) | (x & 0x0F0F0F0F0F0F0F0F) << 4;
    return bits_reverse_bytes64(x);
}

// bits_reverse32 returns the value of x with its bits in reversed order.
static inline uint32_t bits_reverse32(uint32_t x) {
    x = (x >> 1 & 0x55555555) | (x & 0x55555555) << 1;
    x = (x >> 2 & 0x33333333) | (x & 0x33333333) << 2;
    x = (x >> 4 & 0x0F0F0F0F) | (x & 0x0F0F0F0F) << 4;
    return bits_reverse_bytes32(x);
}

// bits_reverse16 returns the value of x with its bits in reversed order.
static inline uint16_t bits_reverse16(uint16_t x) {
    return (uint16_t)(bits_reverse32(x) >> 16);
}

// bits_reverse8 returns the value of x with its bits in reversed order.
static inline uint8_t bits_reverse8(uint8_t x) {
    return (uint8_t)(bits_reverse32(x) >> 24);
}

// bits_reverse returns the value of x with its bits in reversed order.
static inline so_uint bits_reverse(so_uint x) {
    if (bits_uint_size == 32) return bits_reverse32((uint32_t)x);
    return (so_uint)bits_reverse64((uint64_t)x);
}

// --- Len ---

// bits_len64 returns the minimum number of bits required to represent x; the result is 0 for x == 0.
static inline so_int bits_len64(uint64_t x) {
    return 64 - bits_leading_zeros64(x);
}

// bits_len32 returns the minimum number of bits required to represent x; the result is 0 for x == 0.
static inline so_int bits_len32(uint32_t x) {
    return 32 - bits_leading_zeros32(x);
}

// bits_len16 returns the minimum number of bits required to represent x; the result is 0 for x == 0.
static inline so_int bits_len16(uint16_t x) {
    return bits_len32(x);
}

// bits_len8 returns the minimum number of bits required to represent x; the result is 0 for x == 0.
static inline so_int bits_len8(uint8_t x) {
    return bits_len32(x);
}

// bits_len returns the minimum number of bits required to represent x; the result is 0 for x == 0.
static inline so_int bits_len(so_uint x) {
    if (bits_uint_size == 32) return bits_len32((uint32_t)x);
    return bits_len64((uint64_t)x);
}

// --- Add with carry ---

// bits_add64 returns the sum with carry of x, y and carry: sum = x + y + carry.
// The carry input must be 0 or 1; otherwise the behavior is undefined.
// It stores the carry out (0 or 1) in carry_out, if not NULL.
//
// This function's execution time does not depend on the inputs.
static inline uint64_t bits_add64(uint64_t x, uint64_t y, uint64_t carry, uint64_t* carry_out) {
    uint64_t sum = x + y + carry;
    // The sum will overflow if both top bits are set (x & y) or if one of them
    // is (x | y), and a carry from the lower place happened. If such a carry
    // happens, the top bit will be 1 + 0 + 1 = 0 (& ~sum).
    if (carry_out != NULL) *carry_out = ((x & y) | ((x | y) & ~sum)) >> 63;
    return sum;
}

// bits_add32 returns the sum with carry of x, y and carry: sum = x + y + carry.
// The carry input must be 0 or 1; otherwise the behavior is undefined.
// It stores the carry out (0 or 1) in carry_out, if not NULL.
//
// This function's execution time does not depend on the inputs.
static inline uint32_t bits_add32(uint32_t x, uint32_t y, uint32_t carry, uint32_t* carry_out) {
    uint64_t sum = (uint64_t)x + y + carry;
    if (carry_out != NULL) *carry_out = (uint32_t)(sum >> 32);
    return (uint32_t)sum;
}

// bits_add returns the sum with carry of x, y and carry: sum = x + y + carry.
// The carry input must be 0 or 1; otherwise the behavior is undefined.
// It stores the carry out (0 or 1) in carry_out, if not NULL.
//
// This function's execution time does not depend on the inputs.
static inline so_uint bits_add(so_uint x, so_uint y, so_uint carry, so_uint* carry_out) {
    if (bits_uint_size == 32) {
        uint32_t c;
        uint32_t sum = bits_add32((uint32_t)x, (uint32_t)y, (uint32_t)carry, &c);
        if (carry_out != NULL) *carry_out = c;
        return sum;
    }
    uint64_t c;
    uint64_t sum = bits_add64((uint64_t)x, (uint64_t)y, (uint64_t)carry, &c);
    if (carry_out != NULL) *carry_out = (so_uint)c;
    return (so_uint)sum;
}

// --- Subtract with borrow ---

// bits_sub64 returns the difference of x, y and borrow: diff = x - y - borrow.
// The borrow input must be 0 or 1; otherwise the behavior is undefined.
// It stores the borrow out (0 or 1) in borrow_out, if not NULL.
//
// This function's execution time does not depend on the inputs.
static inline uint64_t bits_sub64(uint64_t x, uint64_t y, uint64_t borrow, uint64_t* borrow_out) {
    uint64_t diff = x - y - borrow;
    // The difference will underflow if the top bit of x is not set and the top
    // bit of y is set (~x & y) or if they are the same (~(x ^ y)) and a borrow
    // from the lower place happens. If that borrow happens, the result will be
    // 1 - 1 - 1 = 0 - 0 - 1 = 1 (& diff).
    if (borrow_out != NULL) *borrow_out = ((~x & y) | (~(x ^ y) & diff)) >> 63;
    return diff;
}

// bits_sub32 returns the difference of x, y and borrow: diff = x - y - borrow.
// The borrow input must be 0 or 1; otherwise the behavior is undefined.
// It stores the borrow out (0 or 1) in borrow_out, if not NULL.
//
// This function's execution time does not depend on the inputs.
static inline uint32_t bits_sub32(uint32_t x, uint32_t y, uint32_t borrow, uint32_t* borrow_out) {
    uint32_t diff = x - y - borrow;
    // See bits_sub64 for the bit logic.
    if (borrow_out != NULL) *borrow_out = ((~x & y) | (~(x ^ y) & diff)) >> 31;
    return diff;
}

// bits_sub returns the difference of x, y and borrow: diff = x - y - borrow.
// The borrow input must be 0 or 1; otherwise the behavior is undefined.
// It stores the borrow out (0 or 1) in borrow_out, if not NULL.
//
// This function's execution time does not depend on the inputs.
static inline so_uint bits_sub(so_uint x, so_uint y, so_uint borrow, so_uint* borrow_out) {
    if (bits_uint_size == 32) {
        uint32_t b;
        uint32_t diff = bits_sub32((uint32_t)x, (uint32_t)y, (uint32_t)borrow, &b);
        if (borrow_out != NULL) *borrow_out = b;
        return diff;
    }
    uint64_t b;
    uint64_t diff = bits_sub64((uint64_t)x, (uint64_t)y, (uint64_t)borrow, &b);
    if (borrow_out != NULL) *borrow_out = (so_uint)b;
    return (so_uint)diff;
}

// --- Full-width multiply ---

// bits_mul64 returns the upper half of the 128-bit product of x and y, and
// stores the lower half in lo, if not NULL.
//
// This function's execution time does not depend on the inputs.
static inline uint64_t bits_mul64(uint64_t x, uint64_t y, uint64_t* lo) {
#ifdef __SIZEOF_INT128__
    unsigned __int128 p = (unsigned __int128)x * y;
    if (lo != NULL) *lo = (uint64_t)p;
    return (uint64_t)(p >> 64);
#else
    const uint64_t mask32 = 0xFFFFFFFF;
    uint64_t x0 = x & mask32;
    uint64_t x1 = x >> 32;
    uint64_t y0 = y & mask32;
    uint64_t y1 = y >> 32;
    uint64_t w0 = x0 * y0;
    uint64_t t = x1 * y0 + (w0 >> 32);
    uint64_t w1 = t & mask32;
    uint64_t w2 = t >> 32;
    w1 += x0 * y1;
    if (lo != NULL) *lo = x * y;
    return x1 * y1 + w2 + (w1 >> 32);
#endif
}

// bits_mul32 returns the upper half of the 64-bit product of x and y, and
// stores the lower half in lo, if not NULL.
//
// This function's execution time does not depend on the inputs.
static inline uint32_t bits_mul32(uint32_t x, uint32_t y, uint32_t* lo) {
    uint64_t p = (uint64_t)x * y;
    if (lo != NULL) *lo = (uint32_t)p;
    return (uint32_t)(p >> 32);
}

// bits_mul returns the upper half of the full-width product of x and y, and
// stores the lower half in lo, if not NULL.
//
// This function's execution time does not depend on the inputs.
static inline so_uint bits_mul(so_uint x, so_uint y, so_uint* lo) {
    if (bits_uint_size == 32) {
        uint32_t l;
        uint32_t hi = bits_mul32((uint32_t)x, (uint32_t)y, &l);
        if (lo != NULL) *lo = l;
        return hi;
    }
    uint64_t l;
    uint64_t hi = bits_mul64((uint64_t)x, (uint64_t)y, &l);
    if (lo != NULL) *lo = (so_uint)l;
    return (so_uint)hi;
}

// --- Full-width divide ---

// bits_div64 returns the quotient of (hi, lo) divided by y, with the dividend
// bits' upper half in hi and the lower half in lo. It stores the remainder in
// rem, if not NULL. It panics for y == 0 (division by zero) or y <= hi
// (quotient overflow).
uint64_t bits_div64(uint64_t hi, uint64_t lo, uint64_t y, uint64_t* rem);

// bits_div32 returns the quotient of (hi, lo) divided by y, with the dividend
// bits' upper half in hi and the lower half in lo. It stores the remainder in
// rem, if not NULL. It panics for y == 0 (division by zero) or y <= hi
// (quotient overflow).
uint32_t bits_div32(uint32_t hi, uint32_t lo, uint32_t y, uint32_t* rem);

// bits_div returns the quotient of (hi, lo) divided by y, with the dividend
// bits' upper half in hi and the lower half in lo. It stores the remainder in
// rem, if not NULL. It panics for y == 0 (division by zero) or y <= hi
// (quotient overflow).
so_uint bits_div(so_uint hi, so_uint lo, so_uint y, so_uint* rem);

// bits_rem64 returns the remainder of (hi, lo) divided by y. It panics for
// y == 0 (division by zero) but, unlike bits_div64, it doesn't panic on a
// quotient overflow.
uint64_t bits_rem64(uint64_t hi, uint64_t lo, uint64_t y);

// bits_rem32 returns the remainder of (hi, lo) divided by y. It panics for
// y == 0 (division by zero) but, unlike bits_div32, it doesn't panic on a
// quotient overflow.
uint32_t bits_rem32(uint32_t hi, uint32_t lo, uint32_t y);

// bits_rem returns the remainder of (hi, lo) divided by y. It panics for
// y == 0 (division by zero) but, unlike bits_div, it doesn't panic on a
// quotient overflow.
so_uint bits_rem(so_uint hi, so_uint lo, so_uint y);
