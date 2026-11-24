// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/strings/strings.h"
#include "so/unicode/unicode.h"
#include "so/utf8/utf8.h"

// empty is the "" result of functions that find nothing.
#define empty so_str("")

// --- Runes ---

// decode_rune decodes the rune at the start of s like Go's range loop:
// ASCII directly, otherwise the regular UTF-8 decoding.
static inline so_rune decode_rune(so_string s, so_int* size) {
    if (s.data[0] < utf8_rune_self) {
        *size = 1;
        return s.data[0];
    }
    return utf8_decode_rune_in_string(s, size);
}

// decode_last_rune is like decode_rune for the end of s.
static inline so_rune decode_last_rune(so_string s, so_int* size) {
    if (s.data[s.len - 1] < utf8_rune_self) {
        *size = 1;
        return s.data[s.len - 1];
    }
    return utf8_decode_last_rune_in_string(s, size);
}

// --- Comparison ---

so_int strings_compare(so_string a, so_string b) {
    so_int n = a.len < b.len ? a.len : b.len;
    int cmp = n > 0 ? memcmp(a.data, b.data, (size_t)n) : 0;
    if (cmp != 0) return cmp < 0 ? -1 : +1;
    if (a.len < b.len) return -1;
    if (a.len > b.len) return +1;
    return 0;
}

bool strings_has_prefix(so_string s, so_string prefix) {
    return s.len >= prefix.len && so_string_eq(so_string_slice(s, 0, prefix.len), prefix);
}

bool strings_has_suffix(so_string s, so_string suffix) {
    return s.len >= suffix.len && so_string_eq(so_string_slice(s, s.len - suffix.len, s.len), suffix);
}

bool strings_equal_fold(so_string s, so_string t) {
    // ASCII fast path.
    so_int i = 0;
    so_int n = s.len < t.len ? s.len : t.len;
    for (; i < n; i++) {
        so_byte sr = s.data[i];
        so_byte tr = t.data[i];
        if ((sr | tr) >= utf8_rune_self) break;
        // Easy case.
        if (tr == sr) continue;
        // Make sr < tr to simplify what follows.
        if (tr < sr) {
            so_byte tmp = tr;
            tr = sr;
            sr = tmp;
        }
        // ASCII only, sr/tr must be upper/lower case.
        if ('A' <= sr && sr <= 'Z' && tr == sr + 'a' - 'A') continue;
        return false;
    }
    // Check if we've exhausted both strings.
    if (i == n) return s.len == t.len;

    s = so_string_slice(s, i, s.len);
    t = so_string_slice(t, i, t.len);
    for (so_int j = 0, sn; j < s.len; j += sn) {
        so_rune sr = decode_rune(so_string_slice(s, j, s.len), &sn);
        // If t is exhausted the strings are not equal.
        if (t.len == 0) return false;
        // Extract first rune from second string.
        so_int tn;
        so_rune tr = decode_rune(t, &tn);
        t = so_string_slice(t, tn, t.len);

        // If they match, keep going; if not, return false.

        // Easy case.
        if (tr == sr) continue;
        // Make sr < tr to simplify what follows.
        if (tr < sr) {
            so_rune tmp = tr;
            tr = sr;
            sr = tmp;
        }
        // Fast check for ASCII.
        if (tr < utf8_rune_self) {
            // ASCII only, sr/tr must be upper/lower case.
            if ('A' <= sr && sr <= 'Z' && tr == sr + 'a' - 'A') continue;
            return false;
        }
        // General case. unicode_simple_fold(x) returns the next equivalent
        // rune > x or wraps around to smaller values.
        so_rune r = unicode_simple_fold(sr);
        while (r != sr && r < tr) r = unicode_simple_fold(r);
        if (r == tr) continue;
        return false;
    }
    // First string is empty, so check if the second one is also empty.
    return t.len == 0;
}

// --- Byte search ---

so_int strings_index_byte(so_string s, so_byte c) {
    if (s.len == 0) return -1;
#if __STDC_HOSTED__
    const so_byte* at = memchr(s.data, c, (size_t)s.len);
    return at == NULL ? -1 : at - s.data;
#else
    // Not __builtin_memchr: it may call memchr, which freestanding lacks.
    for (so_int i = 0; i < s.len; i++) {
        if (s.data[i] == c) return i;
    }
    return -1;
#endif
}

so_int strings_last_index_byte(so_string s, so_byte c) {
    for (so_int i = s.len - 1; i >= 0; i--) {
        if (s.data[i] == c) return i;
    }
    return -1;
}

// count_byte returns the number of instances of c in s.
static so_int count_byte(so_string s, so_byte c) {
    so_int n = 0;
    for (so_int i = 0; i < s.len; i++) {
        if (s.data[i] == c) n++;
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
        hash = hash * prime_rk + sep.data[i];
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
        hash = hash * prime_rk + sep.data[i];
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
    return memcmp(s.data + i, sep.data, (size_t)sep.len) == 0;
}

// index_rabin_karp uses the Rabin-Karp search to find the first instance of
// sep in s. It requires 0 < sep.len <= s.len.
static so_int index_rabin_karp(so_string s, so_string sep) {
    uint32_t pow;
    uint32_t hashsep = hash_str(sep, &pow);
    so_int n = sep.len;
    uint32_t h = 0;
    for (so_int i = 0; i < n; i++) {
        h = h * prime_rk + s.data[i];
    }
    if (h == hashsep && equal_at(s, 0, sep)) return 0;
    for (so_int i = n; i < s.len;) {
        h *= prime_rk;
        h += s.data[i];
        h -= pow * s.data[i - n];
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
        h = h * prime_rk + s.data[i];
    }
    if (h == hashsep && equal_at(s, last, sep)) return last;
    for (so_int i = last - 1; i >= 0; i--) {
        h *= prime_rk;
        h += s.data[i];
        h -= pow * s.data[i + n];
        if (h == hashsep && equal_at(s, i, sep)) return i;
    }
    return -1;
}

// --- Substring search ---

so_int strings_index(so_string s, so_string substr) {
    so_int n = substr.len;
    if (n == 0) return 0;
    if (n == 1) return strings_index_byte(s, substr.data[0]);
    if (n == s.len) return so_string_eq(s, substr) ? 0 : -1;
    if (n > s.len) return -1;

    so_byte c0 = substr.data[0];
    so_byte c1 = substr.data[1];
    so_int i = 0;
    so_int t = s.len - n + 1;
    so_int fails = 0;
    while (i < t) {
        if (s.data[i] != c0) {
            so_int o = strings_index_byte(so_string_slice(s, i + 1, t), c0);
            if (o < 0) return -1;
            i += o + 1;
        }
        if (s.data[i + 1] == c1 && equal_at(s, i, substr)) return i;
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
    if (n == 1) return strings_last_index_byte(s, substr.data[0]);
    if (n == s.len) return so_string_eq(s, substr) ? 0 : -1;
    if (n > s.len) return -1;
    return last_index_rabin_karp(s, substr);
}

so_int strings_count(so_string s, so_string substr) {
    if (substr.len == 0) return utf8_rune_count_in_string(s) + 1;
    if (substr.len == 1) return count_byte(s, substr.data[0]);
    so_int n = 0;
    for (;;) {
        so_int i = strings_index(s, substr);
        if (i == -1) return n;
        n++;
        s = so_string_slice(s, i + substr.len, s.len);
    }
}

bool strings_contains(so_string s, so_string substr) {
    return strings_index(s, substr) >= 0;
}

// --- Rune search ---

so_int strings_index_rune(so_string s, so_rune r) {
    if (0 <= r && r < utf8_rune_self) return strings_index_byte(s, (so_byte)r);
    if (r == utf8_rune_error) {
        for (so_int i = 0, n; i < s.len; i += n) {
            if (decode_rune(so_string_slice(s, i, s.len), &n) == utf8_rune_error) return i;
        }
        return -1;
    }
    if (!utf8_valid_rune(r)) return -1;

    // Search for the last byte of the encoding, then check the bytes
    // before it.
    so_byte buf[utf8_utf_max];
    so_int n = utf8_encode_rune((so_bytes){buf, utf8_utf_max, utf8_utf_max}, r);
    so_int last = n - 1;
    so_int i = last;
    so_int fails = 0;
    while (i < s.len) {
        if (s.data[i] != buf[last]) {
            so_int o = strings_index_byte(so_string_slice(s, i + 1, s.len), buf[last]);
            if (o < 0) return -1;
            i += o + 1;
        }
        bool match = true;
        for (so_int j = 1; j < n; j++) {
            if (s.data[i - j] != buf[last - j]) {
                match = false;
                break;
            }
        }
        if (match) return i - last;
        fails++;
        i++;
        if (fails >= 4 + (i >> 4) && i < s.len) break;
    }
    if (i >= s.len) return -1;

    // The byte search keeps failing. Switch to a plain scan that checks
    // the last two bytes first.
    so_byte c0 = buf[last];
    so_byte c1 = buf[last - 1];
    for (; i < s.len; i++) {
        if (s.data[i] != c0 || s.data[i - 1] != c1) continue;
        bool match = true;
        for (so_int k = 2; k < n; k++) {
            if (s.data[i - k] != buf[last - k]) {
                match = false;
                break;
            }
        }
        if (match) return i - last;
    }
    return -1;
}

bool strings_contains_rune(so_string s, so_rune r) {
    return strings_index_rune(s, r) >= 0;
}

// ascii_set is a set of ASCII bytes, indexed by byte.
typedef struct {
    bool has[256];
} ascii_set;

// make_ascii_set fills as with the bytes of chars and reports whether all
// of them are ASCII.
static bool make_ascii_set(ascii_set* as, so_string chars) {
    *as = (ascii_set){0};
    for (so_int i = 0; i < chars.len; i++) {
        so_byte c = chars.data[i];
        if (c >= utf8_rune_self) return false;
        as->has[c] = true;
    }
    return true;
}

// should_use_ascii_set reports whether an ascii_set pays off for a string of
// the given length.
static inline bool should_use_ascii_set(so_int len) {
    return len > 8;
}

so_int strings_index_any(so_string s, so_string chars) {
    if (chars.len == 0) return -1;
    if (chars.len == 1) {
        so_rune r = chars.data[0];
        if (r >= utf8_rune_self) r = utf8_rune_error;
        return strings_index_rune(s, r);
    }
    ascii_set as;
    if (should_use_ascii_set(s.len) && make_ascii_set(&as, chars)) {
        for (so_int i = 0; i < s.len; i++) {
            if (as.has[s.data[i]]) return i;
        }
        return -1;
    }
    for (so_int i = 0, n; i < s.len; i += n) {
        so_rune r = decode_rune(so_string_slice(s, i, s.len), &n);
        if (strings_index_rune(chars, r) >= 0) return i;
    }
    return -1;
}

so_int strings_last_index_any(so_string s, so_string chars) {
    if (chars.len == 0) return -1;
    if (s.len == 1) {
        so_rune rc = s.data[0];
        if (rc >= utf8_rune_self) rc = utf8_rune_error;
        return strings_index_rune(chars, rc) >= 0 ? 0 : -1;
    }
    ascii_set as;
    if (should_use_ascii_set(s.len) && make_ascii_set(&as, chars)) {
        for (so_int i = s.len - 1; i >= 0; i--) {
            if (as.has[s.data[i]]) return i;
        }
        return -1;
    }
    if (chars.len == 1) {
        so_rune rc = chars.data[0];
        if (rc >= utf8_rune_self) rc = utf8_rune_error;
        for (so_int i = s.len, n; i > 0;) {
            so_rune r = decode_last_rune(so_string_slice(s, 0, i), &n);
            i -= n;
            if (r == rc) return i;
        }
        return -1;
    }
    for (so_int i = s.len, n; i > 0;) {
        so_rune r = decode_last_rune(so_string_slice(s, 0, i), &n);
        i -= n;
        if (strings_index_rune(chars, r) >= 0) return i;
    }
    return -1;
}

bool strings_contains_any(so_string s, so_string chars) {
    return strings_index_any(s, chars) >= 0;
}

// index_func is like strings_index_func, but finds the first rune for which
// f(r) == truth.
static so_int index_func(so_string s, bool (*f)(so_rune), bool truth) {
    for (so_int i = 0, n; i < s.len; i += n) {
        if (f(decode_rune(so_string_slice(s, i, s.len), &n)) == truth) return i;
    }
    return -1;
}

// last_index_func is like strings_last_index_func, but finds the last rune
// for which f(r) == truth.
static so_int last_index_func(so_string s, bool (*f)(so_rune), bool truth) {
    for (so_int i = s.len, n; i > 0;) {
        so_rune r = decode_last_rune(so_string_slice(s, 0, i), &n);
        i -= n;
        if (f(r) == truth) return i;
    }
    return -1;
}

so_int strings_index_func(so_string s, bool (*f)(so_rune)) {
    return index_func(s, f, true);
}

so_int strings_last_index_func(so_string s, bool (*f)(so_rune)) {
    return last_index_func(s, f, true);
}

bool strings_contains_func(so_string s, bool (*f)(so_rune)) {
    return strings_index_func(s, f) >= 0;
}

// --- Trim ---

static so_string trim_left_byte(so_string s, so_byte c) {
    while (s.len > 0 && s.data[0] == c) s = so_string_slice(s, 1, s.len);
    return s;
}

static so_string trim_right_byte(so_string s, so_byte c) {
    while (s.len > 0 && s.data[s.len - 1] == c) s = so_string_slice(s, 0, s.len - 1);
    return s;
}

static so_string trim_left_ascii(so_string s, const ascii_set* as) {
    while (s.len > 0 && as->has[s.data[0]]) s = so_string_slice(s, 1, s.len);
    return s;
}

static so_string trim_right_ascii(so_string s, const ascii_set* as) {
    while (s.len > 0 && as->has[s.data[s.len - 1]]) s = so_string_slice(s, 0, s.len - 1);
    return s;
}

static so_string trim_left_unicode(so_string s, so_string cutset) {
    while (s.len > 0) {
        so_int n;
        so_rune r = decode_rune(s, &n);
        if (!strings_contains_rune(cutset, r)) break;
        s = so_string_slice(s, n, s.len);
    }
    return s;
}

static so_string trim_right_unicode(so_string s, so_string cutset) {
    while (s.len > 0) {
        so_int n;
        so_rune r = decode_last_rune(s, &n);
        if (!strings_contains_rune(cutset, r)) break;
        s = so_string_slice(s, 0, s.len - n);
    }
    return s;
}

so_string strings_trim(so_string s, so_string cutset) {
    if (s.len == 0 || cutset.len == 0) return s;
    if (cutset.len == 1 && cutset.data[0] < utf8_rune_self) {
        return trim_left_byte(trim_right_byte(s, cutset.data[0]), cutset.data[0]);
    }
    ascii_set as;
    if (make_ascii_set(&as, cutset)) return trim_left_ascii(trim_right_ascii(s, &as), &as);
    return trim_left_unicode(trim_right_unicode(s, cutset), cutset);
}

so_string strings_trim_left(so_string s, so_string cutset) {
    if (s.len == 0 || cutset.len == 0) return s;
    if (cutset.len == 1 && cutset.data[0] < utf8_rune_self) return trim_left_byte(s, cutset.data[0]);
    ascii_set as;
    if (make_ascii_set(&as, cutset)) return trim_left_ascii(s, &as);
    return trim_left_unicode(s, cutset);
}

so_string strings_trim_right(so_string s, so_string cutset) {
    if (s.len == 0 || cutset.len == 0) return s;
    if (cutset.len == 1 && cutset.data[0] < utf8_rune_self) return trim_right_byte(s, cutset.data[0]);
    ascii_set as;
    if (make_ascii_set(&as, cutset)) return trim_right_ascii(s, &as);
    return trim_right_unicode(s, cutset);
}

so_string strings_trim_left_func(so_string s, bool (*f)(so_rune)) {
    so_int i = index_func(s, f, false);
    if (i == -1) return empty;
    return so_string_slice(s, i, s.len);
}

so_string strings_trim_right_func(so_string s, bool (*f)(so_rune)) {
    so_int i = last_index_func(s, f, false);
    if (i >= 0) {
        so_int n;
        decode_rune(so_string_slice(s, i, s.len), &n);
        i += n;
    } else {
        i++;
    }
    return so_string_slice(s, 0, i);
}

so_string strings_trim_func(so_string s, bool (*f)(so_rune)) {
    return strings_trim_right_func(strings_trim_left_func(s, f), f);
}

// is_ascii_space reports whether c is an ASCII space character.
static inline bool is_ascii_space(so_byte c) {
    return c == '\t' || c == '\n' || c == '\v' || c == '\f' || c == '\r' || c == ' ';
}

so_string strings_trim_space(so_string s) {
    // Fast path for ASCII: look for the first ASCII non-space byte.
    for (so_int lo = 0; lo < s.len; lo++) {
        so_byte c = s.data[lo];
        if (c >= utf8_rune_self) {
            // If we run into a non-ASCII byte, fall back to the slower
            // Unicode-aware method on the remaining bytes.
            return strings_trim_func(so_string_slice(s, lo, s.len), unicode_is_space);
        }
        if (is_ascii_space(c)) continue;
        s = so_string_slice(s, lo, s.len);
        // Now look for the first ASCII non-space byte from the end.
        for (so_int hi = s.len - 1; hi >= 0; hi--) {
            c = s.data[hi];
            if (c >= utf8_rune_self) {
                return strings_trim_right_func(so_string_slice(s, 0, hi + 1), unicode_is_space);
            }
            if (!is_ascii_space(c)) return so_string_slice(s, 0, hi + 1);
        }
    }
    // At this point s is either empty or all ASCII spaces.
    return empty;
}

so_string strings_trim_prefix(so_string s, so_string prefix) {
    if (strings_has_prefix(s, prefix)) return so_string_slice(s, prefix.len, s.len);
    return s;
}

so_string strings_trim_suffix(so_string s, so_string suffix) {
    if (strings_has_suffix(s, suffix)) return so_string_slice(s, 0, s.len - suffix.len);
    return s;
}

// --- Cut ---

bool strings_cut(so_string s, so_string sep, so_string* before, so_string* after) {
    so_int i = strings_index(s, sep);
    // Compute both views before storing: before or after may alias s.
    so_string b = s, a = empty;
    if (i >= 0) {
        b = so_string_slice(s, 0, i);
        a = so_string_slice(s, i + sep.len, s.len);
    }
    if (before != NULL) *before = b;
    if (after != NULL) *after = a;
    return i >= 0;
}

bool strings_cut_prefix(so_string s, so_string prefix, so_string* after) {
    bool found = strings_has_prefix(s, prefix);
    if (after != NULL) *after = found ? so_string_slice(s, prefix.len, s.len) : s;
    return found;
}

bool strings_cut_suffix(so_string s, so_string suffix, so_string* before) {
    bool found = strings_has_suffix(s, suffix);
    if (before != NULL) *before = found ? so_string_slice(s, 0, s.len - suffix.len) : s;
    return found;
}

// --- Iterators ---

enum { seq_split,
       seq_split_after,
       seq_fields,
       seq_lines };

strings_seq strings_split_seq(so_string s, so_string sep) {
    return (strings_seq){.kind = seq_split, .rest = s, .sep = sep};
}

strings_seq strings_split_after_seq(so_string s, so_string sep) {
    return (strings_seq){.kind = seq_split_after, .rest = s, .sep = sep};
}

strings_seq strings_fields_seq(so_string s) {
    return (strings_seq){.kind = seq_fields, .rest = s, .f = unicode_is_space};
}

strings_seq strings_fields_func_seq(so_string s, bool (*f)(so_rune)) {
    return (strings_seq){.kind = seq_fields, .rest = s, .f = f};
}

strings_seq strings_lines(so_string s) {
    return (strings_seq){.kind = seq_lines, .rest = s};
}

// next_split yields the next part for split and split_after.
static bool next_split(strings_seq* it, so_string* part) {
    so_string s = it->rest;
    if (it->sep.len == 0) {
        // Split after each UTF-8 sequence.
        if (s.len == 0) return false;
        so_int size;
        decode_rune(s, &size);
        *part = so_string_slice(s, 0, size);
        it->rest = so_string_slice(s, size, s.len);
        return true;
    }
    so_int i = strings_index(s, it->sep);
    if (i < 0) {
        // The rest is the final part, even if it is empty.
        *part = s;
        it->rest = empty;
        it->done = true;
        return true;
    }
    so_int save = it->kind == seq_split_after ? it->sep.len : 0;
    *part = so_string_slice(s, 0, i + save);
    it->rest = so_string_slice(s, i + it->sep.len, s.len);
    return true;
}

// next_field yields the next run of code points not satisfying it->f.
static bool next_field(strings_seq* it, so_string* part) {
    so_string s = it->rest;
    so_int start = index_func(s, it->f, false);
    if (start < 0) {
        it->rest = empty;
        return false;
    }
    s = so_string_slice(s, start, s.len);
    so_int end = index_func(s, it->f, true);
    if (end < 0) end = s.len;
    *part = so_string_slice(s, 0, end);
    it->rest = so_string_slice(s, end, s.len);
    return true;
}

// next_line yields the next line, including its newline.
static bool next_line(strings_seq* it, so_string* part) {
    so_string s = it->rest;
    if (s.len == 0) return false;
    so_int i = strings_index_byte(s, '\n');
    so_int n = i < 0 ? s.len : i + 1;
    *part = so_string_slice(s, 0, n);
    it->rest = so_string_slice(s, n, s.len);
    return true;
}

bool strings_seq_next(strings_seq* it, so_string* part) {
    if (it->done) return false;
    so_string p;
    bool ok;
    switch (it->kind) {
        case seq_split:
        case seq_split_after:
            ok = next_split(it, &p);
            break;
        case seq_fields:
            ok = next_field(it, &p);
            break;
        default:
            ok = next_line(it, &p);
            break;
    }
    if (!ok) {
        it->done = true;
        return false;
    }
    if (part != NULL) *part = p;
    return true;
}

strings_rune_seq strings_runes_seq(so_string s) {
    return (strings_rune_seq){.s = s};
}

bool strings_rune_seq_next(strings_rune_seq* it, so_int* i, so_rune* r) {
    if (it->i >= it->s.len) return false;
    so_int n;
    so_rune c = decode_rune(so_string_slice(it->s, it->i, it->s.len), &n);
    if (i != NULL) *i = it->i;
    if (r != NULL) *r = c;
    it->i += n;
    return true;
}

// --- Building ---

so_string strings_clone(mem_allocator* a, so_string s) {
    strings_builder b = strings_new_builder(a);
    strings_builder_grow(&b, s.len);
    strings_builder_write_string(&b, s);
    return strings_builder_take(&b);
}

so_string strings_repeat(mem_allocator* a, so_string s, so_int count) {
    // Since we cannot return an error on overflow, we should panic if the
    // repeat will generate an overflow.
    if (count < 0) so_panic("strings_repeat: negative count");
    if (s.len > 0 && count > PTRDIFF_MAX / s.len) so_panic("strings_repeat: output length overflow");
    so_int n = s.len * count;
    if (n == 0) return strings_clone(a, empty);

    // Past a certain chunk size it is counterproductive to use larger chunks
    // as the source of the write, as when the source is too large we are
    // basically just thrashing the CPU D-cache. So if the result length is
    // larger than an empirically-found limit (8KB), we stop growing the
    // source string once the limit is reached and keep reusing the same
    // source string - that should therefore be always resident in the L1
    // cache - until we have completed the construction of the result.
    const so_int chunk_limit = 8 * 1024;
    so_int chunk_max = n;
    if (n > chunk_limit) {
        chunk_max = chunk_limit / s.len * s.len;
        if (chunk_max == 0) chunk_max = s.len;
    }

    strings_builder b = strings_new_builder(a);
    strings_builder_grow(&b, n);
    strings_builder_write_string(&b, s);
    while (strings_builder_len(&b) < n) {
        so_int len = strings_builder_len(&b);
        so_int chunk = n - len;
        if (chunk > len) chunk = len;
        if (chunk > chunk_max) chunk = chunk_max;
        strings_builder_write_string(&b, so_string_slice(strings_builder_string(&b), 0, chunk));
    }
    return strings_builder_take(&b);
}

so_string strings_join(mem_allocator* a, so_strings elems, so_string sep) {
    if (elems.len == 0) return strings_clone(a, empty);
    so_int n = 0;
    if (sep.len > 0 && elems.len > 1) {
        if (sep.len >= PTRDIFF_MAX / (elems.len - 1)) so_panic("strings_join: output length overflow");
        n += sep.len * (elems.len - 1);
    }
    for (so_int i = 0; i < elems.len; i++) {
        if (elems.data[i].len > PTRDIFF_MAX - n) so_panic("strings_join: output length overflow");
        n += elems.data[i].len;
    }

    strings_builder b = strings_new_builder(a);
    strings_builder_grow(&b, n);
    strings_builder_write_string(&b, elems.data[0]);
    for (so_int i = 1; i < elems.len; i++) {
        strings_builder_write_string(&b, sep);
        strings_builder_write_string(&b, elems.data[i]);
    }
    return strings_builder_take(&b);
}

so_string strings_replace(mem_allocator* a, so_string s, so_string old, so_string new, so_int n) {
    if (so_string_eq(old, new) || n == 0) return strings_clone(a, s);

    // Compute number of replacements.
    so_int m = strings_count(s, old);
    if (m == 0) return strings_clone(a, s);
    if (n < 0 || m < n) n = m;

    // Apply replacements to buffer.
    so_int grow = new.len - old.len;
    if (grow > 0 && n > (PTRDIFF_MAX - s.len) / grow) so_panic("strings_replace: output length overflow");
    strings_builder b = strings_new_builder(a);
    strings_builder_grow(&b, s.len + n * grow);
    so_int start = 0;
    if (old.len > 0) {
        for (so_int i = 0; i < n; i++) {
            so_int j = start + strings_index(so_string_slice(s, start, s.len), old);
            strings_builder_write_string(&b, so_string_slice(s, start, j));
            strings_builder_write_string(&b, new);
            start = j + old.len;
        }
    } else {  // old.len == 0
        strings_builder_write_string(&b, new);
        for (so_int i = 0; i < n - 1; i++) {
            so_int wid;
            utf8_decode_rune_in_string(so_string_slice(s, start, s.len), &wid);
            so_int j = start + wid;
            strings_builder_write_string(&b, so_string_slice(s, start, j));
            strings_builder_write_string(&b, new);
            start = j;
        }
    }
    strings_builder_write_string(&b, so_string_slice(s, start, s.len));
    return strings_builder_take(&b);
}

so_string strings_replace_all(mem_allocator* a, so_string s, so_string old, so_string new) {
    return strings_replace(a, s, old, new, -1);
}

so_string strings_map(mem_allocator* a, so_rune (*mapping)(so_rune), so_string s) {
    // Go first looks for the first changed rune so it can return s
    // unchanged. The result here is always fresh, so map every rune. The
    // output usually has the input's length; the builder grows if not.
    strings_builder b = strings_new_builder(a);
    strings_builder_grow(&b, s.len);
    for (so_int i = 0; i < s.len;) {
        so_rune c = s.data[i];
        so_int width = 1;
        if (c >= utf8_rune_self) {
            c = utf8_decode_rune_in_string(so_string_slice(s, i, s.len), &width);
        }
        i += width;
        so_rune r = mapping(c);
        if (r >= 0) strings_builder_write_rune(&b, r);
    }
    return strings_builder_take(&b);
}

// is_ascii reports whether s contains only ASCII bytes.
static bool is_ascii(so_string s) {
    for (so_int i = 0; i < s.len; i++) {
        if (s.data[i] >= utf8_rune_self) return false;
    }
    return true;
}

// map_ascii copies the ASCII string s,shifting the letters from..from+25 by delta.
static so_string map_ascii(mem_allocator* a, so_string s, so_byte from, int delta) {
    strings_builder b = strings_new_builder(a);
    strings_builder_grow(&b, s.len);
    for (so_int i = 0; i < s.len; i++) {
        so_byte c = s.data[i];
        if (from <= c && c <= from + 25) c = (so_byte)(c + delta);
        strings_builder_write_byte(&b, c);
    }
    return strings_builder_take(&b);
}

so_string strings_to_upper(mem_allocator* a, so_string s) {
    if (is_ascii(s)) return map_ascii(a, s, 'a', 'A' - 'a');
    return strings_map(a, unicode_to_upper, s);
}

so_string strings_to_lower(mem_allocator* a, so_string s) {
    if (is_ascii(s)) return map_ascii(a, s, 'A', 'a' - 'A');
    return strings_map(a, unicode_to_lower, s);
}

so_string strings_to_title(mem_allocator* a, so_string s) {
    return strings_map(a, unicode_to_title, s);
}
