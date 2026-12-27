// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Package sha512 implements the SHA-384 and SHA-512 hash algorithms as defined
// in FIPS 180-4. Ported from Go's crypto/sha512.
//
// Nothing in this package allocates memory.
#pragma once

#include "so/builtin/builtin.h"
#include "so/hash/hash.h"
#include "so/io/io.h"

enum {
    sha512_size = 64,         // size of a SHA-512 checksum in bytes
    sha512_size384 = 48,      // size of a SHA-384 checksum in bytes
    sha512_block_size = 128,  // block size of SHA-384 and SHA-512 in bytes
};

// sha512_digest represents the partial evaluation of a SHA-384 or SHA-512
// checksum. A zero value is not usable; initialize with sha512_new or
// sha512_new384 before resetting, writing, or summing. Copying a sha512_digest
// value clones the hash state. All fields are private.
typedef struct sha512_digest {
    uint64_t h[8];
    so_byte x[sha512_block_size];
    uint64_t len;
    so_int nx;
    so_int size;  // sha512_size or sha512_size384
} sha512_digest;

// sha512_new returns a new digest computing the SHA-512 checksum.
sha512_digest sha512_new(void);

// sha512_new384 returns a new digest computing the SHA-384 checksum.
sha512_digest sha512_new384(void);

// sha512_digest_reset resets d to its initial state, preserving its variant
// (SHA-512 or SHA-384). It panics if d was not initialized.
void sha512_digest_reset(sha512_digest* d);

// sha512_digest_write adds p to the running hash.
void sha512_digest_write(sha512_digest* d, so_bytes p);

// sha512_digest_sum writes the current checksum to the start of dst and
// returns so_slice(dst, 0, size), where size is sha512_size or sha512_size384.
// It does not change d, so more data can be written after calling it.
// It panics if dst.len < size.
so_bytes sha512_digest_sum(const sha512_digest* d, so_bytes dst);

// sha512_digest_as_writer returns d as an io_writer whose write method adds
// data to d and never fails. d must outlive the writer.
io_writer sha512_digest_as_writer(sha512_digest* d);

// sha512_sum512 computes the SHA-512 checksum of data, writes it to the
// start of dst, and returns so_slice(dst, 0, sha512_size). It panics if
// dst.len < sha512_size.
so_bytes sha512_sum512(so_bytes dst, so_bytes data);

// sha512_sum384 computes the SHA-384 checksum of data, writes it to the
// start of dst, and returns so_slice(dst, 0, sha512_size384). It panics if
// dst.len < sha512_size384.
so_bytes sha512_sum384(so_bytes dst, so_bytes data);

// sha512_algo and sha512_algo384 are the hash_algo descriptors for
// SHA-512 and SHA-384.
extern const hash_algo sha512_algo;
extern const hash_algo sha512_algo384;
