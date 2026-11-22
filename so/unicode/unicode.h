// Package unicode provides functions to test some properties of Unicode
// code points and to map them between cases. Ported from Go's unicode.
//
// Unlike Go, the range tables are private: the package exposes only the
// predicates and case mappings built on them. There is no is, in, to,
// script or property table support, and no special or folded casing.
#pragma once

#include "so/builtin/builtin.h"

enum {
    unicode_max_rune = 0x10FFFF,        // maximum valid Unicode code point
    unicode_replacement_char = 0xFFFD,  // represents invalid code points
    unicode_max_ascii = 0x7F,           // maximum ASCII value
    unicode_max_latin1 = 0xFF,          // maximum Latin-1 value
};

// unicode_version is the Unicode edition from which the tables are derived.
extern const so_string unicode_version;

// unicode_is_letter reports whether the rune is a letter (category L).
bool unicode_is_letter(so_rune r);

// unicode_is_upper reports whether the rune is an upper case letter.
bool unicode_is_upper(so_rune r);

// unicode_is_lower reports whether the rune is a lower case letter.
bool unicode_is_lower(so_rune r);

// unicode_is_title reports whether the rune is a title case letter.
bool unicode_is_title(so_rune r);

// unicode_is_digit reports whether the rune is a decimal digit.
bool unicode_is_digit(so_rune r);

// unicode_is_space reports whether the rune is a space character as defined
// by Unicode's White Space property; in the Latin-1 space this is
// '\t', '\n', '\v', '\f', '\r', ' ', U+0085 (NEL), U+00A0 (NBSP).
bool unicode_is_space(so_rune r);

// unicode_is_control reports whether the rune is a control character.
bool unicode_is_control(so_rune r);

// unicode_to_upper maps the rune to upper case.
so_rune unicode_to_upper(so_rune r);

// unicode_to_lower maps the rune to lower case.
so_rune unicode_to_lower(so_rune r);

// unicode_to_title maps the rune to title case.
so_rune unicode_to_title(so_rune r);

// unicode_simple_fold iterates over Unicode code points equivalent under
// the Unicode-defined simple case folding. Among the code points equivalent
// to rune (including rune itself), it returns the smallest rune > r if one
// exists, or else the smallest rune >= 0. If r is not a valid Unicode code
// point, it returns r.
//
// For example:
//
//     unicode_simple_fold('A')      = 'a'
//     unicode_simple_fold('a')      = 'A'
//     unicode_simple_fold('K')      = 'k'
//     unicode_simple_fold('k')      = 0x212A (Kelvin symbol, K)
//     unicode_simple_fold(0x212A)   = 'K'
//     unicode_simple_fold('1')      = '1'
//     unicode_simple_fold(-2)       = -2
so_rune unicode_simple_fold(so_rune r);
