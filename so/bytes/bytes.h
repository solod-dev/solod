// Package bytes implements functions for the manipulation of byte slices.
// Ported from Go's bytes, with only the commonly used functions so far.
//
// Trim and cut functions return subslices of the input: the result keeps
// the capacity, so appending to it may overwrite the rest of the input.
// They never allocate. An empty result has len == 0, and unspecified ptr and cap.
//
// Functions that take an allocator (clone, replace) always return a newly
// allocated slice with len == cap. The caller owns it and frees it with
// mem_delete_slice.
#pragma once

#include "so/builtin/builtin.h"
#include "so/mem/mem.h"

// --- Comparison ---

// bytes_equal reports whether a and b are the same length and contain the
// same bytes.
bool bytes_equal(so_bytes a, so_bytes b);

// bytes_compare returns an integer comparing two byte slices
// lexicographically. The result will be 0 if a == b, -1 if a < b, and +1 if
// a > b.
so_int bytes_compare(so_bytes a, so_bytes b);

// bytes_equal_fold reports whether s and t, interpreted as UTF-8 strings,
// are equal under simple Unicode case-folding, which is a more general form
// of case-insensitivity.
bool bytes_equal_fold(so_bytes s, so_bytes t);

// bytes_has_prefix reports whether the byte slice s begins with prefix.
bool bytes_has_prefix(so_bytes s, so_bytes prefix);

// bytes_has_suffix reports whether the byte slice s ends with suffix.
bool bytes_has_suffix(so_bytes s, so_bytes suffix);

// --- Searching ---

// bytes_contains reports whether subslice is within b.
bool bytes_contains(so_bytes b, so_bytes subslice);

// bytes_contains_any reports whether any of the UTF-8-encoded code points in
// chars are within b.
bool bytes_contains_any(so_bytes b, so_string chars);

// bytes_count counts the number of non-overlapping instances of sep in s.
// If sep is empty, bytes_count returns 1 + the number of UTF-8-encoded code
// points in s.
so_int bytes_count(so_bytes s, so_bytes sep);

// bytes_index returns the index of the first instance of sep in s, or -1 if
// sep is not present in s.
so_int bytes_index(so_bytes s, so_bytes sep);

// bytes_last_index returns the index of the last instance of sep in s, or -1
// if sep is not present in s.
so_int bytes_last_index(so_bytes s, so_bytes sep);

// bytes_index_byte returns the index of the first instance of c in b, or -1
// if c is not present in b.
so_int bytes_index_byte(so_bytes b, so_byte c);

// bytes_last_index_byte returns the index of the last instance of c in s, or
// -1 if c is not present in s.
so_int bytes_last_index_byte(so_bytes s, so_byte c);

// bytes_index_any interprets s as a sequence of UTF-8-encoded code points.
// It returns the byte index of the first occurrence in s of any of the code
// points in chars. It returns -1 if chars is empty or if there is no code
// point in common.
so_int bytes_index_any(so_bytes s, so_string chars);

// --- Trimming ---

// bytes_trim returns a subslice of s by slicing off all leading and trailing
// UTF-8-encoded code points contained in cutset.
so_bytes bytes_trim(so_bytes s, so_string cutset);

// bytes_trim_left returns a subslice of s by slicing off all leading
// UTF-8-encoded code points contained in cutset.
so_bytes bytes_trim_left(so_bytes s, so_string cutset);

// bytes_trim_right returns a subslice of s by slicing off all trailing
// UTF-8-encoded code points that are contained in cutset.
so_bytes bytes_trim_right(so_bytes s, so_string cutset);

// bytes_trim_space returns a subslice of s by slicing off all leading and
// trailing white space, as defined by Unicode.
so_bytes bytes_trim_space(so_bytes s);

// bytes_trim_prefix returns s without the provided leading prefix string.
// If s doesn't start with prefix, s is returned unchanged.
so_bytes bytes_trim_prefix(so_bytes s, so_bytes prefix);

// bytes_trim_suffix returns s without the provided trailing suffix string.
// If s doesn't end with suffix, s is returned unchanged.
so_bytes bytes_trim_suffix(so_bytes s, so_bytes suffix);

// --- Cutting ---

// bytes_cut slices s around the first instance of sep, setting before and
// after (if not NULL) to the text before and after sep, and reports whether
// sep appears in s. If sep does not appear in s, before is s and after is
// empty.
bool bytes_cut(so_bytes s, so_bytes sep, so_bytes* before, so_bytes* after);

// bytes_cut_prefix sets after (if not NULL) to s without the provided
// leading prefix and reports whether it found the prefix. If s doesn't start
// with prefix, after is s.
bool bytes_cut_prefix(so_bytes s, so_bytes prefix, so_bytes* after);

// bytes_cut_suffix sets before (if not NULL) to s without the provided
// ending suffix and reports whether it found the suffix. If s doesn't end
// with suffix, before is s.
bool bytes_cut_suffix(so_bytes s, so_bytes suffix, so_bytes* before);

// --- Building ---

// bytes_clone returns a copy of b. The returned slice is allocated; the
// caller owns it.
so_bytes bytes_clone(mem_allocator* a, so_bytes b);

// bytes_replace returns a copy of the slice s with the first n
// non-overlapping instances of old replaced by new. If old is empty, it
// matches at the beginning of the slice and after each UTF-8 sequence,
// yielding up to k+1 replacements for a k-rune slice. If n < 0, there is no
// limit on the number of replacements. The returned slice is allocated; the
// caller owns it.
so_bytes bytes_replace(mem_allocator* a, so_bytes s, so_bytes old, so_bytes new, so_int n);

// bytes_replace_all returns a copy of the slice s with all non-overlapping
// instances of old replaced by new. The returned slice is allocated; the
// caller owns it.
so_bytes bytes_replace_all(mem_allocator* a, so_bytes s, so_bytes old, so_bytes new);
