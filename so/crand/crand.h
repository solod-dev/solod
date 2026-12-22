// Copyright 2010 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Package crand implements a cryptographically secure random number
// generator. Ported from Go's crypto/rand.
//
// The random bytes come from the so_crand_read hook: the random source of
// the operating system in a hosted build, or a definition the target
// supplies in a freestanding one. The functions are safe for concurrent use
// if the hook is (the hosted one is).
//
// Nothing in this package allocates memory.
#pragma once

#include "so/builtin/builtin.h"

enum {
    // The length of a crand_text result: 26 base32 characters (128 bits).
    crand_text_len = 26,
};

// crand_read fills b with cryptographically secure random bytes. It never
// returns an error, and panics if the hook fails to fill b.
void crand_read(so_bytes b);

// crand_text writes a cryptographically random string of crand_text_len
// characters into dst and returns a view of it. The string uses the standard
// base32 alphabet, so it is safe to display and to use in file names, URLs
// and the like. It holds 128 bits of randomness, enough to make a collision
// improbable. It panics if dst.len < crand_text_len.
so_string crand_text(so_bytes dst);

// --- Entropy hook ---

// so_crand_read fills buf with size cryptographically secure random bytes
// and returns the number of bytes written.
//
// Uses the following random source:
//   - Linux, FreeBSD, and Dragonfly - getrandom.
//   - macOS, NetBSD, and OpenBSD - arc4random_buf.
//   - Other POSIX systems - getentropy.
//   - Windows - BCryptGenRandom (requires linking with -lbcrypt).
//   - Freestanding target - target-defined implementation.
so_int so_crand_read(so_byte* buf, so_int size);
