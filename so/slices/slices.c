// Copyright 2021 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Searching and comparing, ported from Go's slices/slices.go.

#include "so/slices/slices.h"

bool slices__equal(const void* a, so_int alen, const void* b, so_int blen, so_int size,
                   cmp_func eq) {
    if (alen != blen) return false;
    const so_byte* p = a;
    const so_byte* q = b;
    for (so_int i = 0; i < alen; i++) {
        if (eq(p + i * size, q + i * size) != 0) return false;
    }
    return true;
}

so_int slices__index(const void* data, so_int len, so_int size, const void* v, cmp_func eq) {
    const so_byte* p = data;
    for (so_int i = 0; i < len; i++) {
        if (eq(p + i * size, v) == 0) return i;
    }
    return -1;
}

int slices__eq_float(const void* a, const void* b) {
    return *(const float*)a != *(const float*)b;
}

int slices__eq_double(const void* a, const void* b) {
    return *(const double*)a != *(const double*)b;
}
