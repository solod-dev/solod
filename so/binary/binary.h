// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Package binary translates between unsigned integers and byte sequences in
// big-endian (be) and little-endian (le) byte order. Ported from Go's encoding/binary.
//
// The functions assemble the bytes with shifts, so they work with any
// alignment, and compilers turn them into a single load or store (plus a
// byte swap on a machine of the other order).
#pragma once

#include "so/builtin/builtin.h"

// --- Big-endian ---

// binary_be_uint16 decodes the first 2 bytes of b as a big-endian uint16.
// It panics if b is too short.
static inline uint16_t binary_be_uint16(so_bytes b) {
    so_assert(b.len >= 2, "binary: index out of range");
    return (uint16_t)(b.data[1] | b.data[0] << 8);
}

// binary_be_put_uint16 encodes v into the first 2 bytes of b in big-endian
// order. It panics if b is too short.
static inline void binary_be_put_uint16(so_bytes b, uint16_t v) {
    so_assert(b.len >= 2, "binary: index out of range");
    b.data[0] = (so_byte)(v >> 8);
    b.data[1] = (so_byte)v;
}

// binary_be_append_uint16 appends the 2 bytes of v in big-endian order to b and
// returns the extended slice. It does not allocate, and panics if b has no free
// capacity for 2 bytes.
static inline so_bytes binary_be_append_uint16(so_bytes b, uint16_t v) {
    return so_append(b, (so_byte)(v >> 8), (so_byte)v);
}

// binary_be_uint32 decodes the first 4 bytes of b as a big-endian uint32.
// It panics if b is too short.
static inline uint32_t binary_be_uint32(so_bytes b) {
    so_assert(b.len >= 4, "binary: index out of range");
    return (uint32_t)b.data[3] | (uint32_t)b.data[2] << 8 |
           (uint32_t)b.data[1] << 16 | (uint32_t)b.data[0] << 24;
}

// binary_be_put_uint32 encodes v into the first 4 bytes of b in big-endian
// order. It panics if b is too short.
static inline void binary_be_put_uint32(so_bytes b, uint32_t v) {
    so_assert(b.len >= 4, "binary: index out of range");
    b.data[0] = (so_byte)(v >> 24);
    b.data[1] = (so_byte)(v >> 16);
    b.data[2] = (so_byte)(v >> 8);
    b.data[3] = (so_byte)v;
}

// binary_be_append_uint32 appends the 4 bytes of v in big-endian order to b and
// returns the extended slice. It does not allocate, and panics if b has no free
// capacity for 4 bytes.
static inline so_bytes binary_be_append_uint32(so_bytes b, uint32_t v) {
    return so_append(b, (so_byte)(v >> 24), (so_byte)(v >> 16),
                     (so_byte)(v >> 8), (so_byte)v);
}

// binary_be_uint64 decodes the first 8 bytes of b as a big-endian uint64.
// It panics if b is too short.
static inline uint64_t binary_be_uint64(so_bytes b) {
    so_assert(b.len >= 8, "binary: index out of range");
    return (uint64_t)b.data[7] | (uint64_t)b.data[6] << 8 |
           (uint64_t)b.data[5] << 16 | (uint64_t)b.data[4] << 24 |
           (uint64_t)b.data[3] << 32 | (uint64_t)b.data[2] << 40 |
           (uint64_t)b.data[1] << 48 | (uint64_t)b.data[0] << 56;
}

// binary_be_put_uint64 encodes v into the first 8 bytes of b in big-endian
// order. It panics if b is too short.
static inline void binary_be_put_uint64(so_bytes b, uint64_t v) {
    so_assert(b.len >= 8, "binary: index out of range");
    b.data[0] = (so_byte)(v >> 56);
    b.data[1] = (so_byte)(v >> 48);
    b.data[2] = (so_byte)(v >> 40);
    b.data[3] = (so_byte)(v >> 32);
    b.data[4] = (so_byte)(v >> 24);
    b.data[5] = (so_byte)(v >> 16);
    b.data[6] = (so_byte)(v >> 8);
    b.data[7] = (so_byte)v;
}

// binary_be_append_uint64 appends the 8 bytes of v in big-endian order to b and
// returns the extended slice. It does not allocate, and panics if b has no free
// capacity for 8 bytes.
static inline so_bytes binary_be_append_uint64(so_bytes b, uint64_t v) {
    return so_append(b, (so_byte)(v >> 56), (so_byte)(v >> 48),
                     (so_byte)(v >> 40), (so_byte)(v >> 32),
                     (so_byte)(v >> 24), (so_byte)(v >> 16),
                     (so_byte)(v >> 8), (so_byte)v);
}

// --- Little-endian ---

// binary_le_uint16 decodes the first 2 bytes of b as a little-endian uint16.
// It panics if b is too short.
static inline uint16_t binary_le_uint16(so_bytes b) {
    so_assert(b.len >= 2, "binary: index out of range");
    return (uint16_t)(b.data[0] | b.data[1] << 8);
}

// binary_le_put_uint16 encodes v into the first 2 bytes of b in little-endian
// order. It panics if b is too short.
static inline void binary_le_put_uint16(so_bytes b, uint16_t v) {
    so_assert(b.len >= 2, "binary: index out of range");
    b.data[0] = (so_byte)v;
    b.data[1] = (so_byte)(v >> 8);
}

// binary_le_append_uint16 appends the 2 bytes of v in little-endian order to b
// and returns the extended slice. It does not allocate, and panics if b has no
// free capacity for 2 bytes.
static inline so_bytes binary_le_append_uint16(so_bytes b, uint16_t v) {
    return so_append(b, (so_byte)v, (so_byte)(v >> 8));
}

// binary_le_uint32 decodes the first 4 bytes of b as a little-endian uint32.
// It panics if b is too short.
static inline uint32_t binary_le_uint32(so_bytes b) {
    so_assert(b.len >= 4, "binary: index out of range");
    return (uint32_t)b.data[0] | (uint32_t)b.data[1] << 8 |
           (uint32_t)b.data[2] << 16 | (uint32_t)b.data[3] << 24;
}

// binary_le_put_uint32 encodes v into the first 4 bytes of b in little-endian
// order. It panics if b is too short.
static inline void binary_le_put_uint32(so_bytes b, uint32_t v) {
    so_assert(b.len >= 4, "binary: index out of range");
    b.data[0] = (so_byte)v;
    b.data[1] = (so_byte)(v >> 8);
    b.data[2] = (so_byte)(v >> 16);
    b.data[3] = (so_byte)(v >> 24);
}

// binary_le_append_uint32 appends the 4 bytes of v in little-endian order to b
// and returns the extended slice. It does not allocate, and panics if b has no
// free capacity for 4 bytes.
static inline so_bytes binary_le_append_uint32(so_bytes b, uint32_t v) {
    return so_append(b, (so_byte)v, (so_byte)(v >> 8), (so_byte)(v >> 16),
                     (so_byte)(v >> 24));
}

// binary_le_uint64 decodes the first 8 bytes of b as a little-endian uint64.
// It panics if b is too short.
static inline uint64_t binary_le_uint64(so_bytes b) {
    so_assert(b.len >= 8, "binary: index out of range");
    return (uint64_t)b.data[0] | (uint64_t)b.data[1] << 8 |
           (uint64_t)b.data[2] << 16 | (uint64_t)b.data[3] << 24 |
           (uint64_t)b.data[4] << 32 | (uint64_t)b.data[5] << 40 |
           (uint64_t)b.data[6] << 48 | (uint64_t)b.data[7] << 56;
}

// binary_le_put_uint64 encodes v into the first 8 bytes of b in little-endian
// order. It panics if b is too short.
static inline void binary_le_put_uint64(so_bytes b, uint64_t v) {
    so_assert(b.len >= 8, "binary: index out of range");
    b.data[0] = (so_byte)v;
    b.data[1] = (so_byte)(v >> 8);
    b.data[2] = (so_byte)(v >> 16);
    b.data[3] = (so_byte)(v >> 24);
    b.data[4] = (so_byte)(v >> 32);
    b.data[5] = (so_byte)(v >> 40);
    b.data[6] = (so_byte)(v >> 48);
    b.data[7] = (so_byte)(v >> 56);
}

// binary_le_append_uint64 appends the 8 bytes of v in little-endian order to b
// and returns the extended slice. It does not allocate, and panics if b has no
// free capacity for 8 bytes.
static inline so_bytes binary_le_append_uint64(so_bytes b, uint64_t v) {
    return so_append(b, (so_byte)v, (so_byte)(v >> 8), (so_byte)(v >> 16),
                     (so_byte)(v >> 24), (so_byte)(v >> 32),
                     (so_byte)(v >> 40), (so_byte)(v >> 48),
                     (so_byte)(v >> 56));
}
