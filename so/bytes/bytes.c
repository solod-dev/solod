// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/bytes/bytes.h"
#include "so/strings/strings.h"

// str views b as a string.
static inline so_string str(so_bytes b) {
    return so_string_from_bytes(b);
}

// --- Comparison ---

bool bytes_equal(so_bytes a, so_bytes b) {
    return so_string_eq(str(a), str(b));
}

so_int bytes_compare(so_bytes a, so_bytes b) {
    return strings_compare(str(a), str(b));
}

bool bytes_equal_fold(so_bytes s, so_bytes t) {
    return strings_equal_fold(str(s), str(t));
}

bool bytes_has_prefix(so_bytes s, so_bytes prefix) {
    return strings_has_prefix(str(s), str(prefix));
}

bool bytes_has_suffix(so_bytes s, so_bytes suffix) {
    return strings_has_suffix(str(s), str(suffix));
}

// --- Searching ---

bool bytes_contains(so_bytes b, so_bytes subslice) {
    return strings_contains(str(b), str(subslice));
}

bool bytes_contains_any(so_bytes b, so_string chars) {
    return strings_contains_any(str(b), chars);
}

so_int bytes_count(so_bytes s, so_bytes sep) {
    return strings_count(str(s), str(sep));
}

so_int bytes_index(so_bytes s, so_bytes sep) {
    return strings_index(str(s), str(sep));
}

so_int bytes_last_index(so_bytes s, so_bytes sep) {
    return strings_last_index(str(s), str(sep));
}

so_int bytes_index_byte(so_bytes b, so_byte c) {
    return strings_index_byte(str(b), c);
}

so_int bytes_last_index_byte(so_bytes s, so_byte c) {
    return strings_last_index_byte(str(s), c);
}

so_int bytes_index_any(so_bytes s, so_string chars) {
    return strings_index_any(str(s), chars);
}

// --- Trimming ---

// sub returns the subslice of s that v views. An empty v may not point
// into s, so it becomes an empty slice.
static so_bytes sub(so_bytes s, so_string v) {
    if (v.len == 0) return (so_bytes){0};
    so_int lo = v.ptr - s.ptr;
    return so_slice(s, lo, lo + v.len);
}

so_bytes bytes_trim(so_bytes s, so_string cutset) {
    return sub(s, strings_trim(str(s), cutset));
}

so_bytes bytes_trim_left(so_bytes s, so_string cutset) {
    return sub(s, strings_trim_left(str(s), cutset));
}

so_bytes bytes_trim_right(so_bytes s, so_string cutset) {
    return sub(s, strings_trim_right(str(s), cutset));
}

so_bytes bytes_trim_space(so_bytes s) {
    return sub(s, strings_trim_space(str(s)));
}

so_bytes bytes_trim_prefix(so_bytes s, so_bytes prefix) {
    if (bytes_has_prefix(s, prefix)) return so_slice(s, prefix.len, s.len);
    return s;
}

so_bytes bytes_trim_suffix(so_bytes s, so_bytes suffix) {
    if (bytes_has_suffix(s, suffix)) return so_slice(s, 0, s.len - suffix.len);
    return s;
}

// --- Cutting ---

bool bytes_cut(so_bytes s, so_bytes sep, so_bytes* before, so_bytes* after) {
    so_int i = bytes_index(s, sep);
    if (i < 0) {
        if (before != NULL) *before = s;
        if (after != NULL) *after = (so_bytes){0};
        return false;
    }
    if (before != NULL) *before = so_slice(s, 0, i);
    if (after != NULL) *after = so_slice(s, i + sep.len, s.len);
    return true;
}

bool bytes_cut_prefix(so_bytes s, so_bytes prefix, so_bytes* after) {
    bool found = bytes_has_prefix(s, prefix);
    if (after != NULL) *after = found ? so_slice(s, prefix.len, s.len) : s;
    return found;
}

bool bytes_cut_suffix(so_bytes s, so_bytes suffix, so_bytes* before) {
    bool found = bytes_has_suffix(s, suffix);
    if (before != NULL) *before = found ? so_slice(s, 0, s.len - suffix.len) : s;
    return found;
}

// --- Building ---

// owned turns a string allocated by the strings package into bytes. Its
// allocation size is s.len, so len == cap and mem_delete_slice frees it.
static so_bytes owned(so_string s) {
    return (so_bytes){(so_byte*)s.ptr, s.len, s.len};
}

so_bytes bytes_clone(mem_allocator* a, so_bytes b) {
    return owned(strings_clone(a, str(b)));
}

so_bytes bytes_replace(mem_allocator* a, so_bytes s, so_bytes old, so_bytes new, so_int n) {
    return owned(strings_replace(a, str(s), str(old), str(new), n));
}

so_bytes bytes_replace_all(mem_allocator* a, so_bytes s, so_bytes old, so_bytes new) {
    return bytes_replace(a, s, old, new, -1);
}
