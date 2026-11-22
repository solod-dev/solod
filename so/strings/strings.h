// Package strings implements simple functions to manipulate UTF-8 encoded
// strings. Ported from Go's strings.
//
// Functions that only read use so_string. To pass so_bytes, use
// so_string_from_bytes for a zero-copy view. To check for equality, use
// so_string_eq in builtin.
#pragma once

#include "so/builtin/builtin.h"

// strings_compare returns an integer comparing two strings lexicographically.
// The result will be 0 if a == b, -1 if a < b, and +1 if a > b.
so_int strings_compare(so_string a, so_string b);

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
