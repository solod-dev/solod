// Package hash provides abstractions for digest algorithms.
//
// hash_algo is a set of functions and sizes that defines a digest algorithm.
// The digest state lives in a hash_state buffer owned by the caller and passed
// to every call, so a hash_algo isn't tied to any specific digest and clients
// such as hmac need no heap allocation.
#pragma once

#include "so/builtin/builtin.h"

// Buffer sizes covering every digest in the library.
enum {
    hash_max_state = 256,  // largest digest state; sha512_digest is 216 bytes
    hash_max_block = 128,  // largest block size; sha512 is 128
    hash_max_size = 64,    // largest digest size; sha512 is 64
};

// hash_state is storage for a digest state. Its contents belong to the
// hash_algo that initialized it, and mean nothing without it.
//
// The alignment covers the widest field any digest state has.
typedef struct hash_state {
    _Alignas(8) so_byte data[hash_max_state];
} hash_state;

// hash_algo is a digest algorithm operating on a state the caller owns.
// Each variant of a digest is a separate hash_algo.
//
// init writes a fresh digest state into s, fully overwriting any previous value.
// write adds p to the running digest.
// sum writes the current digest to the start of dst (panicking if dst.len < size)
// and returns so_slice(dst, 0, size), leaving s unchanged.
typedef struct hash_algo {
    void (*init)(hash_state* s);
    void (*write)(hash_state* s, so_bytes p);
    so_bytes (*sum)(const hash_state* s, so_bytes dst);

    so_int state_size;  // bytes of digest state, at most hash_max_state
    so_int size;        // digest size, at most hash_max_size
    so_int block_size;  // block size, at most hash_max_block
} hash_algo;

// hash_algo_check panics if a is NULL, missing a function, or has sizes
// that do not fit this package's buffer limits. Clients that keep digest
// state call it before using a hash_algo.
static inline void hash_algo_check(const hash_algo* a) {
    so_assert(a != NULL, "hash: nil algo");
    so_assert(a->init != NULL && a->write != NULL && a->sum != NULL, "hash: incomplete algo");
    so_assert(a->state_size > 0 && a->state_size <= hash_max_state, "hash: invalid state size");
    so_assert(a->size > 0 && a->size <= hash_max_size, "hash: invalid digest size");
    so_assert(a->block_size > 0 && a->block_size <= hash_max_block, "hash: invalid block size");
}
