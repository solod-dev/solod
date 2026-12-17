// Copyright 2023 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// https://numpy.org/devdocs/reference/random/upgrading-pcg64.html
// https://github.com/imneme/pcg-cpp/commit/871d0494ee9c9a7b7c43f753e3d8ca47c26f8005

#include "so/binary/binary.h"
#include "so/bits/bits.h"
#include "so/rand/rand.h"

so_error rand_err_unmarshal_pcg = errors_new("rand: invalid PCG encoding");

// pcg_next advances the state and returns its high word, storing the low one
// in lo.
static uint64_t pcg_next(rand_pcg* p, uint64_t* lo) {
    // https://github.com/imneme/pcg-cpp/blob/428802d1a5/include/pcg_random.hpp#L161
    //
    // Numpy's PCG multiplies by the 64-bit value cheap_mul instead of the
    // 128-bit value used here and in the official PCG code. Having no high
    // bits in the multiplier reduces the effect of low bits on the highest
    // bits, and it only saves 1 multiply out of 3.
    const uint64_t mul_hi = UINT64_C(2549297995355413924);
    const uint64_t mul_lo = UINT64_C(4865540595714422341);
    const uint64_t inc_hi = UINT64_C(6364136223846793005);
    const uint64_t inc_lo = UINT64_C(1442695040888963407);

    // state = state * mul + inc
    uint64_t l, c;
    uint64_t h = bits_mul64(p->lo, mul_lo, &l);
    h += p->hi * mul_lo + p->lo * mul_hi;
    l = bits_add64(l, inc_lo, 0, &c);
    h = bits_add64(h, inc_hi, c, NULL);
    p->lo = l;
    p->hi = h;
    *lo = l;
    return h;
}

uint64_t rand_pcg_uint64(rand_pcg* p) {
    uint64_t lo;
    uint64_t hi = pcg_next(p, &lo);

    // DXSM "double xorshift multiply", as Numpy uses and O'Neill suggests,
    // rather than XSL-RR. See https://github.com/golang/go/issues/21835.
    // https://github.com/imneme/pcg-cpp/blob/428802d1a5/include/pcg_random.hpp#L1015
    const uint64_t cheap_mul = UINT64_C(0xda942042e4dd58b5);
    hi ^= hi >> 32;
    hi *= cheap_mul;
    hi ^= hi >> 48;
    hi *= (lo | 1);
    return hi;
}

static uint64_t pcg_source_uint64(void* self) {
    return rand_pcg_uint64(self);
}

rand_source rand_pcg_as_source(rand_pcg* p) {
    return (rand_source){p, pcg_source_uint64};
}

so_bytes rand_pcg_append_binary(rand_pcg* p, so_bytes b) {
    b = so_append(b, 'p', 'c', 'g', ':');
    b = binary_be_append_uint64(b, p->hi);
    return binary_be_append_uint64(b, p->lo);
}

so_error* rand_pcg_unmarshal_binary(rand_pcg* p, so_bytes data) {
    if (data.len != rand_pcg_binary_len || memcmp(data.data, "pcg:", 4) != 0) {
        return &rand_err_unmarshal_pcg;
    }
    p->hi = binary_be_uint64(so_slice(data, 4, 12));
    p->lo = binary_be_uint64(so_slice(data, 12, 20));
    return NULL;
}
