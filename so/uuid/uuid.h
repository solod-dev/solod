// Copyright 2026 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Package uuid provides support for generating, parsing, and formatting
// Universally Unique Identifiers as specified in [RFC 9562]. Ported from Go's uuid.
//
// Random components of new UUIDs come from crand (cryptographically secure).
// Nothing in this package allocates memory, and it works in both hosted and
// freestanding environments.
//
// [RFC 9562]: https://www.rfc-editor.org/rfc/rfc9562.html
#pragma once

#include "so/builtin/builtin.h"
#include "so/time/time.h"

enum {
    // uuid_len is the length of a canonical UUID string:
    // "xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx".
    uuid_len = 36,
};

// uuid_err_invalid reports a malformed UUID string.
extern so_error uuid_err_invalid;

// uuid_uuid is a 128-bit Universally Unique Identifier (RFC 9562).
// The zero value is the Nil UUID (00000000-0000-0000-0000-000000000000).
typedef struct uuid_uuid {
    so_byte bytes[16];
} uuid_uuid;

// --- Creation ---

// uuid_new_v4 returns a new version 4 (random) UUID with 122 bits of
// cryptographic randomness.
uuid_uuid uuid_new_v4(void);

// uuid_new_v7 returns a new version 7 (time-ordered) UUID for the current
// time. It stores a 48-bit Unix millisecond timestamp, a 12-bit sub-millisecond
// fraction in rand_a, and 62 bits of cryptographic randomness.
uuid_uuid uuid_new_v7(void);

// uuid_new_v7_at returns a new version 7 UUID using the given time t.
// Times before the Unix epoch are clamped to 0; times beyond the 48-bit
// millisecond range (year 10889) are clamped to the maximum representable value.
uuid_uuid uuid_new_v7_at(time_time t);

// uuid_nil returns the Nil UUID (00000000-0000-0000-0000-000000000000).
static inline uuid_uuid uuid_nil(void) {
    return (uuid_uuid){{0}};
}

// uuid_max returns the Max UUID (ffffffff-ffff-ffff-ffff-ffffffffffff).
static inline uuid_uuid uuid_max(void) {
    return (uuid_uuid){{
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,  // 1 - 8
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,  // 9 - 16
    }};
}

// --- Parsing and formatting ---

// uuid_parse parses s into out. It accepts strings in these forms
// (case-insensitive hex):
//
//	f81d4fae-7dec-11d0-a765-00a0c91e6bf6
//	{f81d4fae-7dec-11d0-a765-00a0c91e6bf6}
//	urn:uuid:f81d4fae-7dec-11d0-a765-00a0c91e6bf6
//	f81d4fae7dec11d0a76500a0c91e6bf6
//
// On failure, it stores the Nil UUID in out and returns uuid_err_invalid.
so_error* uuid_parse(so_string s, uuid_uuid* out);

// uuid_must_parse is like uuid_parse but panics on error. It is intended
// for hard-coded UUIDs.
uuid_uuid uuid_must_parse(so_string s);

// uuid_string writes the lowercase canonical string representation of u
// into the start of dst and returns a view of it. It panics if dst.len < uuid_len.
so_string uuid_string(uuid_uuid u, so_bytes dst);

// --- Inspection and comparison ---

// uuid_version returns the version number of u (RFC 9562 section 4.2).
static inline so_int uuid_version(uuid_uuid u) {
    return (so_int)(u.bytes[6] >> 4);
}

// uuid_time returns the Unix millisecond timestamp encoded in a version 7
// UUID as a UTC time_time. For non-v7 UUIDs, it returns the zero time_time.
time_time uuid_time(uuid_uuid u);

// uuid_equal reports whether a and b are the same UUID.
bool uuid_equal(uuid_uuid a, uuid_uuid b);

// uuid_compare compares a and b in big-endian byte order (RFC 9562 section 6.11),
// returning -1 if a < b, 0 if a == b, and +1 if a > b.
so_int uuid_compare(uuid_uuid a, uuid_uuid b);
