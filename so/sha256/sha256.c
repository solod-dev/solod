// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/binary/binary.h"
#include "so/bits/bits.h"
#include "so/sha256/sha256.h"

// Initial hash state of SHA-256 (FIPS 180-4, section 5.3.3).
static const uint32_t init256[8] = {
    0x6A09E667, 0xBB67AE85, 0x3C6EF372, 0xA54FF53A,  // 1 - 4
    0x510E527F, 0x9B05688C, 0x1F83D9AB, 0x5BE0CD19,  // 5 - 8
};

// First 32 bits of the fractional parts of the cube roots of the first 64 primes.
static const uint32_t round_const[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5,  //  1 -  4
    0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,  //  5 -  8
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,  //  9 - 12
    0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,  // 13 - 16
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,  // 17 - 20
    0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,  // 21 - 24
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,  // 25 - 28
    0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,  // 29 - 32
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,  // 33 - 36
    0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,  // 37 - 40
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,  // 41 - 44
    0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,  // 45 - 48
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5,  // 49 - 52
    0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,  // 53 - 56
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,  // 57 - 60
    0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,  // 61 - 64
};

// block processes len bytes (a multiple of sha256_block_size) from p.
static void block(uint32_t state[8], const so_byte* p, so_int len) {
    uint32_t w[64];
    uint32_t h0 = state[0], h1 = state[1], h2 = state[2], h3 = state[3];
    uint32_t h4 = state[4], h5 = state[5], h6 = state[6], h7 = state[7];

    while (len >= sha256_block_size) {
        for (so_int i = 0; i < 16; i++) {
            so_int j = i * 4;
            w[i] = (uint32_t)p[j] << 24 | (uint32_t)p[j + 1] << 16 |
                   (uint32_t)p[j + 2] << 8 | (uint32_t)p[j + 3];
        }
        for (so_int i = 16; i < 64; i++) {
            uint32_t v1 = w[i - 2];
            uint32_t t1 = bits_rotate_left32(v1, -17) ^ bits_rotate_left32(v1, -19) ^ (v1 >> 10);
            uint32_t v2 = w[i - 15];
            uint32_t t2 = bits_rotate_left32(v2, -7) ^ bits_rotate_left32(v2, -18) ^ (v2 >> 3);
            w[i] = t1 + w[i - 7] + t2 + w[i - 16];
        }

        uint32_t a = h0, b = h1, c = h2, d = h3;
        uint32_t e = h4, f = h5, g = h6, h = h7;

        for (so_int i = 0; i < 64; i++) {
            uint32_t t1 = h +
                          (bits_rotate_left32(e, -6) ^ bits_rotate_left32(e, -11) ^ bits_rotate_left32(e, -25)) +
                          ((e & f) ^ (~e & g)) + round_const[i] + w[i];
            uint32_t t2 = (bits_rotate_left32(a, -2) ^ bits_rotate_left32(a, -13) ^ bits_rotate_left32(a, -22)) +
                          ((a & b) ^ (a & c) ^ (b & c));

            h = g;
            g = f;
            f = e;
            e = d + t1;
            d = c;
            c = b;
            b = a;
            a = t1 + t2;
        }

        h0 += a;
        h1 += b;
        h2 += c;
        h3 += d;
        h4 += e;
        h5 += f;
        h6 += g;
        h7 += h;

        p += sha256_block_size;
        len -= sha256_block_size;
    }

    state[0] = h0;
    state[1] = h1;
    state[2] = h2;
    state[3] = h3;
    state[4] = h4;
    state[5] = h5;
    state[6] = h6;
    state[7] = h7;
}

sha256_digest sha256_new(void) {
    sha256_digest d;
    sha256_digest_reset(&d);
    return d;
}

void sha256_digest_reset(sha256_digest* d) {
    memcpy(d->h, init256, sizeof init256);
    d->nx = 0;
    d->len = 0;
}

void sha256_digest_write(sha256_digest* d, so_bytes p) {
    if (p.len == 0) return;
    d->len += (uint64_t)p.len;
    const so_byte* src = p.data;
    so_int rem = p.len;
    if (d->nx > 0) {
        so_int n = sha256_block_size - d->nx;
        if (n > rem) n = rem;
        memcpy(d->x + d->nx, src, (size_t)n);
        d->nx += n;
        if (d->nx == sha256_block_size) {
            block(d->h, d->x, sha256_block_size);
            d->nx = 0;
        }
        src += n;
        rem -= n;
    }
    if (rem >= sha256_block_size) {
        so_int n = rem & ~(so_int)(sha256_block_size - 1);
        block(d->h, src, n);
        src += n;
        rem -= n;
    }
    if (rem > 0) {
        memcpy(d->x, src, (size_t)rem);
        d->nx = rem;
    }
}

// check_sum finalizes d and writes the checksum to dst. It mutates d, so
// callers pass a copy when the running state must stay intact.
static so_bytes check_sum(sha256_digest* d, so_bytes dst) {
    so_assert(dst.len >= sha256_size, "sha256: destination buffer too short");

    // Padding: add a 1 bit and 0 bits until 56 bytes mod 64.
    uint64_t len = d->len;
    so_byte tmp[sha256_block_size + 8] = {0};
    tmp[0] = 0x80;
    so_int t = (len % 64 < 56) ? (so_int)(56 - len % 64) : (so_int)(64 + 56 - len % 64);

    // Length in bits.
    binary_be_put_uint64((so_bytes){tmp + t, 8, 8}, len << 3);
    sha256_digest_write(d, (so_bytes){tmp, t + 8, t + 8});
    so_assert(d->nx == 0, "sha256: incomplete final block");

    for (so_int i = 0; i < 8; i++) {
        binary_be_put_uint32((so_bytes){dst.data + i * 4, 4, 4}, d->h[i]);
    }
    return so_slice(dst, 0, sha256_size);
}

so_bytes sha256_digest_sum(const sha256_digest* d, so_bytes dst) {
    sha256_digest d0 = *d;
    return check_sum(&d0, dst);
}

static so_error* digest_write(void* self, so_bytes p, so_int* n) {
    sha256_digest_write(self, p);
    *n = p.len;
    return NULL;
}

io_writer sha256_digest_as_writer(sha256_digest* d) {
    return (io_writer){.self = d, .write = digest_write};
}

so_bytes sha256_sum256(so_bytes dst, so_bytes data) {
    sha256_digest d = sha256_new();
    sha256_digest_write(&d, data);
    return check_sum(&d, dst);
}

// --- hash_algo ---

_Static_assert(sizeof(sha256_digest) <= hash_max_state, "sha256_digest exceeds hash_max_state");
_Static_assert(_Alignof(sha256_digest) <= _Alignof(hash_state), "sha256_digest alignment exceeds hash_state");

static void algo_init(hash_state* s) {
    sha256_digest d = sha256_new();
    memcpy(s->data, &d, sizeof d);
}

static void algo_write(hash_state* s, so_bytes p) {
    sha256_digest d;
    memcpy(&d, s->data, sizeof d);
    sha256_digest_write(&d, p);
    memcpy(s->data, &d, sizeof d);
}

static so_bytes algo_sum(const hash_state* s, so_bytes dst) {
    sha256_digest d;
    memcpy(&d, s->data, sizeof d);
    return check_sum(&d, dst);
}

const hash_algo sha256_algo = {
    .init = algo_init,
    .write = algo_write,
    .sum = algo_sum,
    .state_size = (so_int)sizeof(sha256_digest),
    .size = sha256_size,
    .block_size = sha256_block_size,
};
