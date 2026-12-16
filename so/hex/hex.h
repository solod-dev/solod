// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Package hex implements hexadecimal encoding and decoding.
// Ported from Go's encoding/hex.
//
// Encoding writes lower-case digits; decoding accepts both cases.
#pragma once

#include "so/builtin/builtin.h"
#include "so/mem/mem.h"

// --- Errors ---

// hex_err_length reports an attempt to decode an odd-length input.
extern so_error hex_err_length;

// hex_err_invalid_byte reports a byte in the input that is not a hexadecimal
// digit. It does not carry the byte; when decoding stopped after n bytes,
// the invalid byte is src[2n] or src[2n+1].
extern so_error hex_err_invalid_byte;

// --- Lengths ---

// hex_encoded_len returns the length of an encoding of n source bytes.
// Specifically, it returns n * 2.
static inline so_int hex_encoded_len(so_int n) {
    return n * 2;
}

// hex_decoded_len returns the length of a decoding of x source bytes.
// Specifically, it returns x / 2.
static inline so_int hex_decoded_len(so_int x) {
    return x / 2;
}

// --- Encoding and decoding ---

// hex_encode encodes src into hex_encoded_len(src.len) bytes of dst. As a
// convenience, it returns the number of bytes written to dst, but this value
// is always hex_encoded_len(src.len). It panics if dst is too short.
so_int hex_encode(so_bytes dst, so_bytes src);

// hex_decode decodes src into hex_decoded_len(src.len) bytes of dst, and
// stores the number of bytes written to dst in n, which may be NULL. It
// panics if dst is too short.
//
// hex_decode expects that src contains only hexadecimal characters and that
// src has even length. If the input is malformed, it returns
// hex_err_invalid_byte or hex_err_length, and n is the number of bytes
// decoded before the error. An invalid byte is reported even if it is the
// last byte of an odd-length input.
so_error* hex_decode(so_bytes dst, so_bytes src, so_int* n);

// hex_encode_to_string returns the hexadecimal encoding of src.
// The returned string is allocated; the caller owns it.
so_string hex_encode_to_string(mem_allocator* a, so_bytes src);

// hex_decode_string stores the bytes represented by the hexadecimal string s
// in out. The out slice is allocated; the caller owns it.
//
// hex_decode_string expects that s contains only hexadecimal characters and
// that s has even length. If the input is malformed, it returns the error
// (see hex_decode) and sets out to an empty slice without allocating. Use
// hex_decode to get the bytes decoded before the error.
so_error* hex_decode_string(mem_allocator* a, so_string s, so_bytes* out);
