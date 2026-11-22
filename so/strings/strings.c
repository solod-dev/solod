// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/strings/strings.h"

#include "so/utf8/utf8.h"

// --- Byte search ---

so_int strings_compare(so_string a, so_string b) {
    so_int n = a.len < b.len ? a.len : b.len;
    int cmp = n > 0 ? memcmp(a.ptr, b.ptr, (size_t)n) : 0;
    if (cmp != 0) return cmp < 0 ? -1 : +1;
    if (a.len < b.len) return -1;
    if (a.len > b.len) return +1;
    return 0;
}

so_int strings_index_byte(so_string s, so_byte c) {
    if (s.len == 0) return -1;
#if __STDC_HOSTED__
    const so_byte* at = memchr(s.ptr, c, (size_t)s.len);
    return at == NULL ? -1 : at - s.ptr;
#else
    // Not __builtin_memchr: it may call memchr, which freestanding lacks.
    for (so_int i = 0; i < s.len; i++) {
        if (s.ptr[i] == c) return i;
    }
    return -1;
#endif
}

so_int strings_last_index_byte(so_string s, so_byte c) {
    for (so_int i = s.len - 1; i >= 0; i--) {
        if (s.ptr[i] == c) return i;
    }
    return -1;
}

// count_byte returns the number of instances of c in s.
static so_int count_byte(so_string s, so_byte c) {
    so_int n = 0;
    for (so_int i = 0; i < s.len; i++) {
        if (s.ptr[i] == c) n++;
    }
    return n;
}

// --- Rabin-Karp ---

// prime_rk is the prime base used in the Rabin-Karp algorithm.
#define prime_rk 16777619u

// hash_str returns the hash of sep and stores in pow the multiplicative
// factor needed to remove a byte from the start of the hash window.
static uint32_t hash_str(so_string sep, uint32_t* pow) {
    uint32_t hash = 0;
    for (so_int i = 0; i < sep.len; i++) {
        hash = hash * prime_rk + sep.ptr[i];
    }
    uint32_t p = 1, sq = prime_rk;
    for (so_int i = sep.len; i > 0; i >>= 1) {
        if (i & 1) p *= sq;
        sq *= sq;
    }
    *pow = p;
    return hash;
}

// hash_str_rev is like hash_str for the reverse of sep.
static uint32_t hash_str_rev(so_string sep, uint32_t* pow) {
    uint32_t hash = 0;
    for (so_int i = sep.len - 1; i >= 0; i--) {
        hash = hash * prime_rk + sep.ptr[i];
    }
    uint32_t p = 1, sq = prime_rk;
    for (so_int i = sep.len; i > 0; i >>= 1) {
        if (i & 1) p *= sq;
        sq *= sq;
    }
    *pow = p;
    return hash;
}

// equal_at reports whether s holds sep at index i.
static inline bool equal_at(so_string s, so_int i, so_string sep) {
    return memcmp(s.ptr + i, sep.ptr, (size_t)sep.len) == 0;
}

// index_rabin_karp uses the Rabin-Karp search to find the first instance of
// sep in s. It requires 0 < sep.len <= s.len.
static so_int index_rabin_karp(so_string s, so_string sep) {
    uint32_t pow;
    uint32_t hashsep = hash_str(sep, &pow);
    so_int n = sep.len;
    uint32_t h = 0;
    for (so_int i = 0; i < n; i++) {
        h = h * prime_rk + s.ptr[i];
    }
    if (h == hashsep && equal_at(s, 0, sep)) return 0;
    for (so_int i = n; i < s.len;) {
        h *= prime_rk;
        h += s.ptr[i];
        h -= pow * s.ptr[i - n];
        i++;
        if (h == hashsep && equal_at(s, i - n, sep)) return i - n;
    }
    return -1;
}

// last_index_rabin_karp uses the Rabin-Karp search from the end of s to find
// the last instance of sep in s. It requires 0 < sep.len <= s.len.
static so_int last_index_rabin_karp(so_string s, so_string sep) {
    uint32_t pow;
    uint32_t hashsep = hash_str_rev(sep, &pow);
    so_int n = sep.len;
    so_int last = s.len - n;
    uint32_t h = 0;
    for (so_int i = s.len - 1; i >= last; i--) {
        h = h * prime_rk + s.ptr[i];
    }
    if (h == hashsep && equal_at(s, last, sep)) return last;
    for (so_int i = last - 1; i >= 0; i--) {
        h *= prime_rk;
        h += s.ptr[i];
        h -= pow * s.ptr[i + n];
        if (h == hashsep && equal_at(s, i, sep)) return i;
    }
    return -1;
}

// --- Substring search ---

so_int strings_index(so_string s, so_string substr) {
    so_int n = substr.len;
    if (n == 0) return 0;
    if (n == 1) return strings_index_byte(s, substr.ptr[0]);
    if (n == s.len) return so_string_eq(s, substr) ? 0 : -1;
    if (n > s.len) return -1;

    so_byte c0 = substr.ptr[0];
    so_byte c1 = substr.ptr[1];
    so_int i = 0;
    so_int t = s.len - n + 1;
    so_int fails = 0;
    while (i < t) {
        if (s.ptr[i] != c0) {
            so_int o = strings_index_byte(so_string_slice(s, i + 1, t), c0);
            if (o < 0) return -1;
            i += o + 1;
        }
        if (s.ptr[i + 1] == c1 && equal_at(s, i, substr)) return i;
        i++;
        fails++;
        if (fails >= 4 + (i >> 4) && i < t) {
            // The byte search keeps failing. Switch to Rabin-Karp, which
            // takes linear time in the worst case.
            so_int j = index_rabin_karp(so_string_slice(s, i, s.len), substr);
            return j < 0 ? -1 : i + j;
        }
    }
    return -1;
}

so_int strings_last_index(so_string s, so_string substr) {
    so_int n = substr.len;
    if (n == 0) return s.len;
    if (n == 1) return strings_last_index_byte(s, substr.ptr[0]);
    if (n == s.len) return so_string_eq(s, substr) ? 0 : -1;
    if (n > s.len) return -1;
    return last_index_rabin_karp(s, substr);
}

so_int strings_count(so_string s, so_string substr) {
    if (substr.len == 0) return utf8_rune_count(s) + 1;
    if (substr.len == 1) return count_byte(s, substr.ptr[0]);
    so_int n = 0;
    for (;;) {
        so_int i = strings_index(s, substr);
        if (i == -1) return n;
        n++;
        s = so_string_slice(s, i + substr.len, s.len);
    }
}
