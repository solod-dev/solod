// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/hmac/hmac.h"

hmac_mac hmac_new(const hash_algo* algo, so_bytes key) {
    hash_algo_check(algo);
    hmac_mac h = {.algo = algo};

    so_byte key_sum[hash_max_size];
    if (key.len > algo->block_size) {
        // Keys longer than one block are hashed first.
        hash_state s;
        algo->init(&s);
        algo->write(&s, key);
        key = algo->sum(&s, so_make_slice(so_bytes, key_sum));
    }

    // Keys shorter than one block are zero-padded. Precompute the inner and
    // outer states after absorbing ipad and opad (FIPS 198-1, section 6).
    so_byte pad[hash_max_block] = {0};
    if (key.len > 0) {
        memcpy(pad, key.data, (size_t)key.len);
    }
    for (so_int i = 0; i < algo->block_size; i++) {
        pad[i] ^= 0x36;
    }
    algo->init(&h.ipad);
    algo->write(&h.ipad, (so_bytes){pad, algo->block_size, algo->block_size});

    // Switch pad from (K0 ^ 0x36) to (K0 ^ 0x5c).
    for (so_int i = 0; i < algo->block_size; i++) {
        pad[i] ^= 0x36 ^ 0x5c;
    }
    algo->init(&h.opad);
    algo->write(&h.opad, (so_bytes){pad, algo->block_size, algo->block_size});

    memcpy(h.inner.data, h.ipad.data, (size_t)algo->state_size);
    return h;
}

void hmac_mac_reset(hmac_mac* h) {
    so_assert(h->algo != NULL, "hmac: uninitialized mac");
    memcpy(h->inner.data, h->ipad.data, (size_t)h->algo->state_size);
}

void hmac_mac_write(hmac_mac* h, so_bytes p) {
    so_assert(h->algo != NULL, "hmac: uninitialized mac");
    h->algo->write(&h->inner, p);
}

so_bytes hmac_mac_sum(const hmac_mac* h, so_bytes dst) {
    so_assert(h->algo != NULL, "hmac: uninitialized mac");
    const hash_algo* algo = h->algo;
    so_assert(dst.len >= algo->size, "hmac: destination buffer too short");

    so_byte inner_buf[hash_max_size];
    so_bytes inner_sum = algo->sum(&h->inner, so_make_slice(so_bytes, inner_buf));

    hash_state outer;
    memcpy(outer.data, h->opad.data, (size_t)algo->state_size);
    algo->write(&outer, inner_sum);
    return algo->sum(&outer, dst);
}

static so_error* mac_write(void* self, so_bytes p, so_int* n) {
    hmac_mac_write(self, p);
    *n = p.len;
    return NULL;
}

io_writer hmac_mac_as_writer(hmac_mac* h) {
    return (io_writer){.self = h, .write = mac_write};
}

so_int hmac_mac_size(const hmac_mac* h) {
    so_assert(h->algo != NULL, "hmac: uninitialized mac");
    return h->algo->size;
}

so_int hmac_mac_block_size(const hmac_mac* h) {
    so_assert(h->algo != NULL, "hmac: uninitialized mac");
    return h->algo->block_size;
}

bool hmac_equal(so_bytes mac1, so_bytes mac2) {
    if (mac1.len != mac2.len) {
        return false;
    }
    volatile uint32_t diff = 0;
    for (so_int i = 0; i < mac1.len; i++) {
        diff |= (uint32_t)(mac1.data[i] ^ mac2.data[i]);
    }
    return diff == 0;
}
