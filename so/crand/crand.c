// Copyright 2010 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/crand/crand.h"

void crand_read(so_bytes b) {
    if (b.len == 0) return;
    if (so_crand_read(b.data, b.len) != b.len) {
        so_panic("crand: no entropy (define so_crand_read for this target)");
    }
}

so_string crand_text(so_bytes dst) {
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
    so_assert(dst.len >= crand_text_len, "crand_text: dst too short");
    so_bytes b = so_slice(dst, 0, crand_text_len);
    crand_read(b);
    // 32 divides 256, so taking each byte modulo 32 keeps the characters
    // uniform.
    for (so_int i = 0; i < b.len; i++) {
        b.data[i] = (so_byte)alphabet[b.data[i] % 32];
    }
    return so_bytes_string(b);
}
