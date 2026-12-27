// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/binary/binary.h"
#include "so/bits/bits.h"
#include "so/sha512/sha512.h"

// Initial hash state of SHA-512 (FIPS 180-4, section 5.3.5).
static const uint64_t init512[8] = {
    0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL, 0x3c6ef372fe94f82bULL, 0xa54ff53a5f1d36f1ULL,  // 1 - 4
    0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL, 0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL,  // 5 - 8
};

// Initial hash state of SHA-384 (FIPS 180-4, section 5.3.4).
static const uint64_t init384[8] = {
    0xcbbb9d5dc1059ed8ULL, 0x629a292a367cd507ULL, 0x9159015a3070dd17ULL, 0x152fecd8f70e5939ULL,  // 1 - 4
    0x67332667ffc00b31ULL, 0x8eb44a8768581511ULL, 0xdb0c2e0d64f98fa7ULL, 0x47b5481dbefa4fa4ULL,  // 5 - 8
};

// First 64 bits of the fractional parts of the cube roots of the first 80 primes.
static const uint64_t round_const[80] = {
    0x428a2f98d728ae22ULL, 0x7137449123ef65cdULL, 0xb5c0fbcfec4d3b2fULL, 0xe9b5dba58189dbbcULL,  //  1 -  4
    0x3956c25bf348b538ULL, 0x59f111f1b605d019ULL, 0x923f82a4af194f9bULL, 0xab1c5ed5da6d8118ULL,  //  5 -  8
    0xd807aa98a3030242ULL, 0x12835b0145706fbeULL, 0x243185be4ee4b28cULL, 0x550c7dc3d5ffb4e2ULL,  //  9 - 12
    0x72be5d74f27b896fULL, 0x80deb1fe3b1696b1ULL, 0x9bdc06a725c71235ULL, 0xc19bf174cf692694ULL,  // 13 - 16
    0xe49b69c19ef14ad2ULL, 0xefbe4786384f25e3ULL, 0x0fc19dc68b8cd5b5ULL, 0x240ca1cc77ac9c65ULL,  // 17 - 20
    0x2de92c6f592b0275ULL, 0x4a7484aa6ea6e483ULL, 0x5cb0a9dcbd41fbd4ULL, 0x76f988da831153b5ULL,  // 21 - 24
    0x983e5152ee66dfabULL, 0xa831c66d2db43210ULL, 0xb00327c898fb213fULL, 0xbf597fc7beef0ee4ULL,  // 25 - 28
    0xc6e00bf33da88fc2ULL, 0xd5a79147930aa725ULL, 0x06ca6351e003826fULL, 0x142929670a0e6e70ULL,  // 29 - 32
    0x27b70a8546d22ffcULL, 0x2e1b21385c26c926ULL, 0x4d2c6dfc5ac42aedULL, 0x53380d139d95b3dfULL,  // 33 - 36
    0x650a73548baf63deULL, 0x766a0abb3c77b2a8ULL, 0x81c2c92e47edaee6ULL, 0x92722c851482353bULL,  // 37 - 40
    0xa2bfe8a14cf10364ULL, 0xa81a664bbc423001ULL, 0xc24b8b70d0f89791ULL, 0xc76c51a30654be30ULL,  // 41 - 44
    0xd192e819d6ef5218ULL, 0xd69906245565a910ULL, 0xf40e35855771202aULL, 0x106aa07032bbd1b8ULL,  // 45 - 48
    0x19a4c116b8d2d0c8ULL, 0x1e376c085141ab53ULL, 0x2748774cdf8eeb99ULL, 0x34b0bcb5e19b48a8ULL,  // 49 - 52
    0x391c0cb3c5c95a63ULL, 0x4ed8aa4ae3418acbULL, 0x5b9cca4f7763e373ULL, 0x682e6ff3d6b2b8a3ULL,  // 53 - 56
    0x748f82ee5defb2fcULL, 0x78a5636f43172f60ULL, 0x84c87814a1f0ab72ULL, 0x8cc702081a6439ecULL,  // 57 - 60
    0x90befffa23631e28ULL, 0xa4506cebde82bde9ULL, 0xbef9a3f7b2c67915ULL, 0xc67178f2e372532bULL,  // 61 - 64
    0xca273eceea26619cULL, 0xd186b8c721c0c207ULL, 0xeada7dd6cde0eb1eULL, 0xf57d4f7fee6ed178ULL,  // 65 - 68
    0x06f067aa72176fbaULL, 0x0a637dc5a2c898a6ULL, 0x113f9804bef90daeULL, 0x1b710b35131c471bULL,  // 69 - 72
    0x28db77f523047d84ULL, 0x32caab7b40c72493ULL, 0x3c9ebe0a15c9bebcULL, 0x431d67c49c100d4cULL,  // 73 - 76
    0x4cc5d4becb3e42b6ULL, 0x597f299cfc657e2aULL, 0x5fcb6fab3ad6faecULL, 0x6c44198c4a475817ULL,  // 77 - 80
};

// block processes len bytes (a multiple of sha512_block_size) from p.
static void block(uint64_t state[8], const so_byte* p, so_int len) {
    uint64_t w[80];
    uint64_t h0 = state[0], h1 = state[1], h2 = state[2], h3 = state[3];
    uint64_t h4 = state[4], h5 = state[5], h6 = state[6], h7 = state[7];

    while (len >= sha512_block_size) {
        for (so_int i = 0; i < 16; i++) {
            so_int j = i * 8;
            w[i] = (uint64_t)p[j] << 56 | (uint64_t)p[j + 1] << 48 |
                   (uint64_t)p[j + 2] << 40 | (uint64_t)p[j + 3] << 32 |
                   (uint64_t)p[j + 4] << 24 | (uint64_t)p[j + 5] << 16 |
                   (uint64_t)p[j + 6] << 8 | (uint64_t)p[j + 7];
        }
        for (so_int i = 16; i < 80; i++) {
            uint64_t v1 = w[i - 2];
            uint64_t t1 = bits_rotate_left64(v1, -19) ^ bits_rotate_left64(v1, -61) ^ (v1 >> 6);
            uint64_t v2 = w[i - 15];
            uint64_t t2 = bits_rotate_left64(v2, -1) ^ bits_rotate_left64(v2, -8) ^ (v2 >> 7);
            w[i] = t1 + w[i - 7] + t2 + w[i - 16];
        }

        uint64_t a = h0, b = h1, c = h2, d = h3;
        uint64_t e = h4, f = h5, g = h6, h = h7;

        for (so_int i = 0; i < 80; i++) {
            uint64_t t1 = h +
                          (bits_rotate_left64(e, -14) ^ bits_rotate_left64(e, -18) ^ bits_rotate_left64(e, -41)) +
                          ((e & f) ^ (~e & g)) + round_const[i] + w[i];
            uint64_t t2 = (bits_rotate_left64(a, -28) ^ bits_rotate_left64(a, -34) ^ bits_rotate_left64(a, -39)) +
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

        p += sha512_block_size;
        len -= sha512_block_size;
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

sha512_digest sha512_new(void) {
    sha512_digest d = {.size = sha512_size};
    sha512_digest_reset(&d);
    return d;
}

sha512_digest sha512_new384(void) {
    sha512_digest d = {.size = sha512_size384};
    sha512_digest_reset(&d);
    return d;
}

void sha512_digest_reset(sha512_digest* d) {
    if (d->size == sha512_size) {
        memcpy(d->h, init512, sizeof init512);
    } else if (d->size == sha512_size384) {
        memcpy(d->h, init384, sizeof init384);
    } else {
        so_panic("sha512: uninitialized digest");
    }
    d->nx = 0;
    d->len = 0;
}

void sha512_digest_write(sha512_digest* d, so_bytes p) {
    if (p.len == 0) return;
    d->len += (uint64_t)p.len;
    const so_byte* src = p.data;
    so_int rem = p.len;
    if (d->nx > 0) {
        so_int n = sha512_block_size - d->nx;
        if (n > rem) n = rem;
        memcpy(d->x + d->nx, src, (size_t)n);
        d->nx += n;
        if (d->nx == sha512_block_size) {
            block(d->h, d->x, sha512_block_size);
            d->nx = 0;
        }
        src += n;
        rem -= n;
    }
    if (rem >= sha512_block_size) {
        so_int n = rem & ~(so_int)(sha512_block_size - 1);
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
static so_bytes check_sum(sha512_digest* d, so_bytes dst) {
    so_assert(d->size == sha512_size || d->size == sha512_size384, "sha512: uninitialized digest");
    so_assert(dst.len >= d->size, "sha512: destination buffer too short");

    // Padding: add a 1 bit and 0 bits until 112 bytes mod 128.
    uint64_t len = d->len;
    so_byte tmp[sha512_block_size + 16] = {0};
    tmp[0] = 0x80;
    so_int t = (len % 128 < 112) ? (so_int)(112 - len % 128) : (so_int)(128 + 112 - len % 128);

    // 128-bit length in bits.
    binary_be_put_uint64((so_bytes){tmp + t, 8, 8}, len >> 61);
    binary_be_put_uint64((so_bytes){tmp + t + 8, 8, 8}, len << 3);
    sha512_digest_write(d, (so_bytes){tmp, t + 16, t + 16});
    so_assert(d->nx == 0, "sha512: incomplete final block");

    so_int words = d->size / 8;
    for (so_int i = 0; i < words; i++) {
        binary_be_put_uint64((so_bytes){dst.data + i * 8, 8, 8}, d->h[i]);
    }
    return so_slice(dst, 0, d->size);
}

so_bytes sha512_digest_sum(const sha512_digest* d, so_bytes dst) {
    sha512_digest d0 = *d;
    return check_sum(&d0, dst);
}

static so_error* digest_write(void* self, so_bytes p, so_int* n) {
    sha512_digest_write(self, p);
    *n = p.len;
    return NULL;
}

io_writer sha512_digest_as_writer(sha512_digest* d) {
    return (io_writer){.self = d, .write = digest_write};
}

so_bytes sha512_sum512(so_bytes dst, so_bytes data) {
    sha512_digest d = sha512_new();
    sha512_digest_write(&d, data);
    return check_sum(&d, dst);
}

so_bytes sha512_sum384(so_bytes dst, so_bytes data) {
    sha512_digest d = sha512_new384();
    sha512_digest_write(&d, data);
    return check_sum(&d, dst);
}

// --- hash_algo ---

_Static_assert(sizeof(sha512_digest) <= hash_max_state, "sha512_digest exceeds hash_max_state");
_Static_assert(_Alignof(sha512_digest) <= _Alignof(hash_state), "sha512_digest alignment exceeds hash_state");

static void algo_init512(hash_state* s) {
    sha512_digest d = sha512_new();
    memcpy(s->data, &d, sizeof d);
}

static void algo_init384(hash_state* s) {
    sha512_digest d = sha512_new384();
    memcpy(s->data, &d, sizeof d);
}

static void algo_write(hash_state* s, so_bytes p) {
    sha512_digest d;
    memcpy(&d, s->data, sizeof d);
    sha512_digest_write(&d, p);
    memcpy(s->data, &d, sizeof d);
}

static so_bytes algo_sum(const hash_state* s, so_bytes dst) {
    sha512_digest d;
    memcpy(&d, s->data, sizeof d);
    return check_sum(&d, dst);
}

const hash_algo sha512_algo = {
    .init = algo_init512,
    .write = algo_write,
    .sum = algo_sum,
    .state_size = (so_int)sizeof(sha512_digest),
    .size = sha512_size,
    .block_size = sha512_block_size,
};

const hash_algo sha512_algo384 = {
    .init = algo_init384,
    .write = algo_write,
    .sum = algo_sum,
    .state_size = (so_int)sizeof(sha512_digest),
    .size = sha512_size384,
    .block_size = sha512_block_size,
};
