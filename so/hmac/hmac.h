// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Package hmac implements the Keyed-Hash Message Authentication Code (HMAC)
// as defined in FIPS 198-1. Ported from Go's crypto/hmac.
//
// The underlying digest is selected by the hash_algo passed to hmac_new, so
// this package does not depend on any concrete digest implementation.
// Receivers should compare MACs with hmac_equal to avoid timing side-channels.
//
// Nothing in this package allocates memory.
#pragma once

#include "so/builtin/builtin.h"
#include "so/hash/hash.h"
#include "so/io/io.h"

// hmac_mac computes a keyed hash over a digest algorithm.
// A zero value is not usable; initialize with hmac_new before use.
// Copying an hmac_mac value clones its state. All fields are private.
typedef struct hmac_mac {
    const hash_algo* algo;
    hash_state inner;
    hash_state ipad;  // inner state after hashing K0 ^ 0x36
    hash_state opad;  // outer state after hashing K0 ^ 0x5c
} hmac_mac;

// hmac_new returns a new HMAC using the given digest algorithm and key.
hmac_mac hmac_new(const hash_algo* algo, so_bytes key);

// hmac_mac_reset restores h to the state it had right after hmac_new,
// keeping the key.
void hmac_mac_reset(hmac_mac* h);

// hmac_mac_write adds p to the running MAC.
void hmac_mac_write(hmac_mac* h, so_bytes p);

// hmac_mac_sum writes the current MAC to the start of dst and returns
// so_slice(dst, 0, size). It does not change h, so more data can be written
// after calling it. It panics if dst.len < hmac_mac_size(h).
so_bytes hmac_mac_sum(const hmac_mac* h, so_bytes dst);

// hmac_mac_as_writer returns h as an io_writer whose write method adds data
// to h and never fails. h must outlive the writer.
io_writer hmac_mac_as_writer(hmac_mac* h);

// hmac_mac_size returns the number of bytes hmac_mac_sum writes.
so_int hmac_mac_size(const hmac_mac* h);

// hmac_mac_block_size returns the block size of the underlying digest.
so_int hmac_mac_block_size(const hmac_mac* h);

// hmac_equal reports whether mac1 and mac2 are equal without leaking timing
// information when their lengths match.
bool hmac_equal(so_bytes mac1, so_bytes mac2);
