// Package strings implements simple functions to manipulate UTF-8 encoded
// strings. Ported from Go's strings.
//
// Functions that only read (contains, index, etc.) take so_string.
// To pass so_bytes, use so_string_from_bytes for a zero-copy view.
// To check for equality, use so_string_eq in builtin.
//
// Functions that take an allocator (clone, repeat, etc.) always return
// a newly allocated string, even when it equals the input. The caller
// owns it and frees it with mem_delete_string. Trim and cut functions
// return a view of the input. They never allocate.
//
// The _func functions take a plain function pointer, such as unicode_is_space.
#pragma once

#include "so/builtin/builtin.h"
#include "so/mem/mem.h"

// --- Comparison ---

// strings_compare returns an integer comparing two strings lexicographically.
// The result will be 0 if a == b, -1 if a < b, and +1 if a > b.
so_int strings_compare(so_string a, so_string b);

// strings_has_prefix reports whether the string s begins with prefix.
bool strings_has_prefix(so_string s, so_string prefix);

// strings_has_suffix reports whether the string s ends with suffix.
bool strings_has_suffix(so_string s, so_string suffix);

// strings_equal_fold reports whether s and t, interpreted as UTF-8 strings,
// are equal under simple Unicode case-folding, which is a more general form
// of case-insensitivity.
bool strings_equal_fold(so_string s, so_string t);

// --- Search ---

// strings_contains reports whether substr is within s.
bool strings_contains(so_string s, so_string substr);

// strings_contains_any reports whether any Unicode code points in chars are
// within s.
bool strings_contains_any(so_string s, so_string chars);

// strings_contains_rune reports whether the Unicode code point r is within s.
bool strings_contains_rune(so_string s, so_rune r);

// strings_contains_func reports whether any Unicode code points r within s
// satisfy f(r).
bool strings_contains_func(so_string s, bool (*f)(so_rune));

// strings_count counts the number of non-overlapping instances of substr in s.
// If substr is an empty string, it returns 1 + the number of Unicode code
// points in s.
so_int strings_count(so_string s, so_string substr);

// strings_index returns the index of the first instance of substr in s, or -1
// if substr is not present in s.
so_int strings_index(so_string s, so_string substr);

// strings_last_index returns the index of the last instance of substr in s,
// or -1 if substr is not present in s.
so_int strings_last_index(so_string s, so_string substr);

// strings_index_byte returns the index of the first instance of c in s, or -1
// if c is not present in s.
so_int strings_index_byte(so_string s, so_byte c);

// strings_last_index_byte returns the index of the last instance of c in s,
// or -1 if c is not present in s.
so_int strings_last_index_byte(so_string s, so_byte c);

// strings_index_rune returns the index of the first instance of the Unicode
// code point r, or -1 if rune is not present in s. If r is utf8_rune_error,
// it returns the first instance of any invalid UTF-8 byte sequence.
so_int strings_index_rune(so_string s, so_rune r);

// strings_index_any returns the index of the first instance of any Unicode
// code point from chars in s, or -1 if no Unicode code point from chars is
// present in s.
so_int strings_index_any(so_string s, so_string chars);

// strings_last_index_any returns the index of the last instance of any
// Unicode code point from chars in s, or -1 if no Unicode code point from
// chars is present in s.
so_int strings_last_index_any(so_string s, so_string chars);

// strings_index_func returns the index into s of the first Unicode code point
// satisfying f(c), or -1 if none do.
so_int strings_index_func(so_string s, bool (*f)(so_rune));

// strings_last_index_func returns the index into s of the last Unicode code
// point satisfying f(c), or -1 if none do.
so_int strings_last_index_func(so_string s, bool (*f)(so_rune));

// --- Trim ---

// strings_trim returns a view of s with all leading and trailing Unicode
// code points contained in cutset removed.
so_string strings_trim(so_string s, so_string cutset);

// strings_trim_left returns a view of s with all leading Unicode code points
// contained in cutset removed. To remove a prefix, use strings_trim_prefix.
so_string strings_trim_left(so_string s, so_string cutset);

// strings_trim_right returns a view of s with all trailing Unicode code
// points contained in cutset removed. To remove a suffix, use
// strings_trim_suffix.
so_string strings_trim_right(so_string s, so_string cutset);

// strings_trim_space returns a view of s with all leading and trailing white
// space removed, as defined by Unicode.
so_string strings_trim_space(so_string s);

// strings_trim_prefix returns a view of s without the provided leading prefix string.
// If s doesn't start with prefix, s is returned unchanged.
so_string strings_trim_prefix(so_string s, so_string prefix);

// strings_trim_suffix returns a view of s without the provided trailing suffix string.
// If s doesn't end with suffix, s is returned unchanged.
so_string strings_trim_suffix(so_string s, so_string suffix);

// strings_trim_func returns a view of s with all leading and trailing Unicode
// code points c satisfying f(c) removed.
so_string strings_trim_func(so_string s, bool (*f)(so_rune));

// strings_trim_left_func returns a view of s with all leading Unicode code
// points c satisfying f(c) removed.
so_string strings_trim_left_func(so_string s, bool (*f)(so_rune));

// strings_trim_right_func returns a view of s with all trailing Unicode code
// points c satisfying f(c) removed.
so_string strings_trim_right_func(so_string s, bool (*f)(so_rune));

// --- Cut ---

// strings_cut slices s around the first instance of sep, setting before and
// after (if not NULL) to views of the text before and after sep. It reports
// whether sep appears in s. If sep does not appear in s, before is s and
// after is "".
//
// s is passed by value, so before or after may point to the variable passed as s.
bool strings_cut(so_string s, so_string sep, so_string* before, so_string* after);

// strings_cut_prefix sets after (if not NULL) to a view of s without the
// provided leading prefix string and reports whether it found the prefix.
// If s doesn't start with prefix, after is s and it returns false. If prefix
// is the empty string, after is s and it returns true.
bool strings_cut_prefix(so_string s, so_string prefix, so_string* after);

// strings_cut_suffix sets before (if not NULL) to a view of s without the
// provided ending suffix string and reports whether it found the suffix.
// If s doesn't end with suffix, before is s and it returns false. If suffix
// is the empty string, before is s and it returns true.
bool strings_cut_suffix(so_string s, so_string suffix, so_string* before);

// --- Building ---

// strings_clone returns a fresh copy of s. The returned string is allocated;
// the caller owns it.
so_string strings_clone(mem_allocator* a, so_string s);

// strings_repeat returns a new string consisting of count copies of the
// string s. The returned string is allocated; the caller owns it.
//
// It panics if count is negative or if the result of (s.len * count)
// overflows.
so_string strings_repeat(mem_allocator* a, so_string s, so_int count);

// strings_join concatenates the elements of elems to create a single string.
// The separator string sep is placed between elements in the resulting
// string. The returned string is allocated; the caller owns it.
so_string strings_join(mem_allocator* a, so_strings elems, so_string sep);

// strings_replace returns a copy of the string s with the first n
// non-overlapping instances of old replaced by new. If old is empty, it
// matches at the beginning of the string and after each UTF-8 sequence,
// yielding up to k+1 replacements for a k-rune string. If n < 0, there is no
// limit on the number of replacements. The returned string is allocated; the
// caller owns it.
so_string strings_replace(mem_allocator* a, so_string s, so_string old, so_string new, so_int n);

// strings_replace_all returns a copy of the string s with all
// non-overlapping instances of old replaced by new. If old is empty, it
// matches at the beginning of the string and after each UTF-8 sequence,
// yielding up to k+1 replacements for a k-rune string. The returned string
// is allocated; the caller owns it.
so_string strings_replace_all(mem_allocator* a, so_string s, so_string old, so_string new);
