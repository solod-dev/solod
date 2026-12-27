// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Package sha256 implements the SHA-256 hash algorithm as defined in FIPS 180-4.
// Ported from Go's crypto/sha256.
//
// Nothing in this package allocates memory.
#pragma once

#include "so/builtin/builtin.h"
#include "so/hash/hash.h"
#include "so/io/io.h"

enum {
    sha256_size = 32,        // size of a SHA-256 checksum in bytes
    sha256_block_size = 64,  // block size of SHA-256 in bytes
};

// sha256_digest represents the partial evaluation of a SHA-256 checksum.
// A zero value is not usable; call sha256_new or sha256_digest_reset before
// writing. Copying a sha256_digest value clones the hash state.
// All fields are private.
typedef struct sha256_digest {
    uint32_t h[8];
    so_byte x[sha256_block_size];
    so_int nx;
    uint64_t len;
} sha256_digest;

// sha256_new returns a new digest computing the SHA-256 checksum.
sha256_digest sha256_new(void);

// sha256_digest_reset resets d to its initial state.
void sha256_digest_reset(sha256_digest* d);

// sha256_digest_write adds p to the running hash.
void sha256_digest_write(sha256_digest* d, so_bytes p);

// sha256_digest_sum writes the current checksum to the start of dst and
// returns so_slice(dst, 0, sha256_size). It does not change d, so more data
// can be written after calling it. It panics if dst.len < sha256_size.
so_bytes sha256_digest_sum(const sha256_digest* d, so_bytes dst);

// sha256_digest_as_writer returns d as an io_writer whose write method adds
// data to d and never fails. d must outlive the writer.
io_writer sha256_digest_as_writer(sha256_digest* d);

// sha256_sum256 computes the SHA-256 checksum of data, writes it to the
// start of dst, and returns so_slice(dst, 0, sha256_size). It panics if
// dst.len < sha256_size.
so_bytes sha256_sum256(so_bytes dst, so_bytes data);

// sha256_algo is the hash_algo descriptor for SHA-256.
extern const hash_algo sha256_algo;
