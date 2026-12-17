// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/rand/rand.h"
#include "so/bits/bits.h"
#include "so/crand/crand.h"

int64_t rand_rand_int64(rand_rand* r) {
    return (int64_t)(rand_source_uint64(r->src) & ~(UINT64_C(1) << 63));
}

uint32_t rand_rand_uint32(rand_rand* r) {
    return (uint32_t)(rand_source_uint64(r->src) >> 32);
}

uint64_t rand_rand_uint64(rand_rand* r) {
    return rand_source_uint64(r->src);
}

int32_t rand_rand_int32(rand_rand* r) {
    return (int32_t)(rand_source_uint64(r->src) >> 33);
}

so_int rand_rand_int(rand_rand* r) {
    return (so_int)((so_uint)rand_source_uint64(r->src) << 1 >> 1);
}

so_uint rand_rand_uint(rand_rand* r) {
    return (so_uint)rand_source_uint64(r->src);
}

// uint32n is an identical computation to uint64n but in 32-bit math, for
// 32-bit targets. It gives the same output sequence as uint64n.
static uint32_t uint32n(rand_rand* r, uint32_t n) {
    if ((n & (n - 1)) == 0) {  // n is a power of two, can mask
        return (uint32_t)rand_rand_uint64(r) & (n - 1);
    }
    // In terms of 32-bit halves, uint64n computes
    //   x1:x0 := r.Uint64()
    //   0:hi, lo1:lo0 := bits.Mul64(x1:x0, 0:n)
    // Writing it out with bits_mul32 avoids the computations involving the
    // zeros.
    uint32_t lo0, lo1a, lo1b, lo1, hi, c;
    uint64_t x = rand_rand_uint64(r);
    lo1a = bits_mul32((uint32_t)x, n, &lo0);
    hi = bits_mul32((uint32_t)(x >> 32), n, &lo1b);
    lo1 = bits_add32(lo1a, lo1b, 0, &c);
    hi += c;
    if (lo1 == 0 && lo0 < n) {
        uint64_t n64 = n;
        uint32_t thresh = (uint32_t)(-n64 % n64);
        while (lo1 == 0 && lo0 < thresh) {
            x = rand_rand_uint64(r);
            lo1a = bits_mul32((uint32_t)x, n, &lo0);
            hi = bits_mul32((uint32_t)(x >> 32), n, &lo1b);
            lo1 = bits_add32(lo1a, lo1b, 0, &c);
            hi += c;
        }
    }
    return hi;
}

// uint64n returns a uniform value in [0,n) for any n, without checks.
static uint64_t uint64n(rand_rand* r, uint64_t n) {
    if (bits_uint_size == 32 && (uint64_t)(uint32_t)n == n) {
        return uint32n(r, (uint32_t)n);
    }
    if ((n & (n - 1)) == 0) {  // n is a power of two, can mask
        return rand_rand_uint64(r) & (n - 1);
    }

    // To reduce a uniform x in [0,2⁶⁴) to [0,n), take the high word of the
    // 128-bit product x*n, which is (x*n)/2⁶⁴. Each output k comes from the
    // products in [k*2⁶⁴,(k+1)*2⁶⁴), and there are either floor(2⁶⁴/n) or
    // ceil(2⁶⁴/n) of them. Rejecting the products in
    // [k*2⁶⁴, k*2⁶⁴+(2⁶⁴%n)) leaves exactly floor(2⁶⁴/n) for each k, so the
    // result is uniform. In 64-bit math, 2⁶⁴ % n = -n % n. The threshold is
    // below n, so the expensive division is needed only when lo < n.
    //
    // See also:
    // https://lemire.me/blog/2016/06/27/a-fast-alternative-to-the-modulo-reduction
    // https://lemire.me/blog/2016/06/30/fast-random-shuffling
    uint64_t lo;
    uint64_t hi = bits_mul64(rand_rand_uint64(r), n, &lo);
    if (lo < n) {
        uint64_t thresh = -n % n;
        while (lo < thresh) {
            hi = bits_mul64(rand_rand_uint64(r), n, &lo);
        }
    }
    return hi;
}

int64_t rand_rand_int64n(rand_rand* r, int64_t n) {
    so_assert(n > 0, "rand: invalid argument to int64n");
    return (int64_t)uint64n(r, (uint64_t)n);
}

uint64_t rand_rand_uint64n(rand_rand* r, uint64_t n) {
    so_assert(n != 0, "rand: invalid argument to uint64n");
    return uint64n(r, n);
}

int32_t rand_rand_int32n(rand_rand* r, int32_t n) {
    so_assert(n > 0, "rand: invalid argument to int32n");
    return (int32_t)uint64n(r, (uint64_t)n);
}

uint32_t rand_rand_uint32n(rand_rand* r, uint32_t n) {
    so_assert(n != 0, "rand: invalid argument to uint32n");
    return (uint32_t)uint64n(r, n);
}

so_int rand_rand_intn(rand_rand* r, so_int n) {
    so_assert(n > 0, "rand: invalid argument to intn");
    return (so_int)uint64n(r, (uint64_t)n);
}

so_uint rand_rand_uintn(rand_rand* r, so_uint n) {
    so_assert(n != 0, "rand: invalid argument to uintn");
    return (so_uint)uint64n(r, n);
}

double rand_rand_float64(rand_rand* r) {
    // There are exactly 1<<53 doubles in [0,1). Use intn(1<<53) / (1<<53).
    return (double)(rand_rand_uint64(r) << 11 >> 11) / (double)(UINT64_C(1) << 53);
}

float rand_rand_float32(rand_rand* r) {
    // There are exactly 1<<24 floats in [0,1). Use intn(1<<24) / (1<<24).
    return (float)(rand_rand_uint32(r) << 8 >> 8) / (float)(1 << 24);
}

// --- Top-level functions ---

// global_src and global_rand are the generator of the calling thread.
// global_rand.src.self is NULL until the first top-level call seeds it.
static _Thread_local rand_pcg global_src;
static _Thread_local rand_rand global_rand;

// seed_ticket numbers the calls to the fallback sequence of seed.
static uint32_t seed_ticket;

// seed returns a 64-bit seed from so_crand_read or, if the hook writes
// nothing, from a fixed sequence.
static uint64_t seed(void) {
    so_byte b[8];
    if (so_crand_read(b, 8) == 8) {
        uint64_t s;
        memcpy(&s, b, 8);
        return s;
    }
    // SplitMix64 mixes the ticket into a well-distributed 64-bit seed. On a
    // target with no atomics the add is not thread-safe, which at worst gives
    // two threads the same seed.
    uint32_t n = __atomic_fetch_add(&seed_ticket, 1u, __ATOMIC_RELAXED);
    uint64_t x = ((uint64_t)n + 1) * UINT64_C(0x9e3779b97f4a7c15);
    x ^= x >> 30;
    x *= UINT64_C(0xbf58476d1ce4e5b9);
    x ^= x >> 27;
    x *= UINT64_C(0x94d049bb133111eb);
    x ^= x >> 31;
    return x;
}

// global returns the generator of the calling thread, seeding it on the
// first call.
static rand_rand* global(void) {
    if (global_rand.src.self == NULL) {
        uint64_t s1 = seed();
        uint64_t s2 = seed();
        global_src = rand_new_pcg(s1, s2);
        global_rand = rand_new(rand_pcg_as_source(&global_src));
    }
    return &global_rand;
}

int64_t rand_int64(void) {
    return rand_rand_int64(global());
}

uint32_t rand_uint32(void) {
    return rand_rand_uint32(global());
}

uint64_t rand_uint64(void) {
    return rand_rand_uint64(global());
}

int32_t rand_int32(void) {
    return rand_rand_int32(global());
}

so_int rand_int(void) {
    return rand_rand_int(global());
}

so_uint rand_uint(void) {
    return rand_rand_uint(global());
}

int64_t rand_int64n(int64_t n) {
    return rand_rand_int64n(global(), n);
}

uint64_t rand_uint64n(uint64_t n) {
    return rand_rand_uint64n(global(), n);
}

int32_t rand_int32n(int32_t n) {
    return rand_rand_int32n(global(), n);
}

uint32_t rand_uint32n(uint32_t n) {
    return rand_rand_uint32n(global(), n);
}

so_int rand_intn(so_int n) {
    return rand_rand_intn(global(), n);
}

so_uint rand_uintn(so_uint n) {
    return rand_rand_uintn(global(), n);
}

double rand_float64(void) {
    return rand_rand_float64(global());
}

float rand_float32(void) {
    return rand_rand_float32(global());
}

double rand_norm_float64(void) {
    return rand_rand_norm_float64(global());
}

double rand_exp_float64(void) {
    return rand_rand_exp_float64(global());
}
