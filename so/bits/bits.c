// Copyright 2017 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/bits/bits.h"

uint64_t bits_div64(uint64_t hi, uint64_t lo, uint64_t y, uint64_t* rem) {
    if (y == 0) so_panic("bits_div64: integer divide by zero");
    if (y <= hi) so_panic("bits_div64: integer overflow");

    // If high part is zero, we can directly return the results.
    if (hi == 0) {
        if (rem != NULL) *rem = lo % y;
        return lo / y;
    }

    unsigned s = (unsigned)bits_leading_zeros64(y);
    y <<= s;

    const uint64_t two32 = (uint64_t)1 << 32;
    const uint64_t mask32 = two32 - 1;
    uint64_t yn1 = y >> 32;
    uint64_t yn0 = y & mask32;
    // C does not define a shift by 64. Two shifts keep every count below 64,
    // and give zero when s is zero.
    uint64_t un32 = hi << s | lo >> 1 >> (63 - s);
    uint64_t un10 = lo << s;
    uint64_t un1 = un10 >> 32;
    uint64_t un0 = un10 & mask32;
    uint64_t q1 = un32 / yn1;
    uint64_t rhat = un32 - q1 * yn1;

    while (q1 >= two32 || q1 * yn0 > two32 * rhat + un1) {
        q1--;
        rhat += yn1;
        if (rhat >= two32) break;
    }

    uint64_t un21 = un32 * two32 + un1 - q1 * y;
    uint64_t q0 = un21 / yn1;
    rhat = un21 - q0 * yn1;

    while (q0 >= two32 || q0 * yn0 > two32 * rhat + un0) {
        q0--;
        rhat += yn1;
        if (rhat >= two32) break;
    }

    if (rem != NULL) *rem = (un21 * two32 + un0 - q0 * y) >> s;
    return q1 * two32 + q0;
}

uint32_t bits_div32(uint32_t hi, uint32_t lo, uint32_t y, uint32_t* rem) {
    if (y == 0) so_panic("bits_div32: integer divide by zero");
    if (y <= hi) so_panic("bits_div32: integer overflow");
    uint64_t z = (uint64_t)hi << 32 | lo;
    if (rem != NULL) *rem = (uint32_t)(z % y);
    return (uint32_t)(z / y);
}

so_uint bits_div(so_uint hi, so_uint lo, so_uint y, so_uint* rem) {
    if (bits_uint_size == 32) {
        uint32_t r;
        uint32_t q = bits_div32((uint32_t)hi, (uint32_t)lo, (uint32_t)y, &r);
        if (rem != NULL) *rem = r;
        return q;
    }
    uint64_t r;
    uint64_t q = bits_div64((uint64_t)hi, (uint64_t)lo, (uint64_t)y, &r);
    if (rem != NULL) *rem = (so_uint)r;
    return (so_uint)q;
}

uint64_t bits_rem64(uint64_t hi, uint64_t lo, uint64_t y) {
    if (y == 0) so_panic("bits_rem64: integer divide by zero");
    // We scale down hi so that hi < y, then use bits_div64 to compute the
    // rem with the guarantee that it won't panic on quotient overflow.
    // Given that
    //   hi ≡ hi%y    (mod y)
    // we have
    //   hi<<64 + lo ≡ (hi%y)<<64 + lo    (mod y)
    uint64_t rem;
    bits_div64(hi % y, lo, y, &rem);
    return rem;
}

uint32_t bits_rem32(uint32_t hi, uint32_t lo, uint32_t y) {
    if (y == 0) so_panic("bits_rem32: integer divide by zero");
    return (uint32_t)(((uint64_t)hi << 32 | lo) % y);
}

so_uint bits_rem(so_uint hi, so_uint lo, so_uint y) {
    if (bits_uint_size == 32) return bits_rem32((uint32_t)hi, (uint32_t)lo, (uint32_t)y);
    return (so_uint)bits_rem64((uint64_t)hi, (uint64_t)lo, (uint64_t)y);
}
