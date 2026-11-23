// Package utf8 implements functions and constants to support text encoded
// in UTF-8. It includes functions to translate between runes and UTF-8 byte
// sequences. Ported from Go's unicode/utf8.
#pragma once

#include "so/builtin/builtin.h"

// Numbers fundamental to the encoding.
enum {
    utf8_rune_error = 0xFFFD,  // the "error" rune or "Unicode replacement character"
    utf8_rune_self = 0x80,     // characters below utf8_rune_self are represented as themselves in a single byte
    utf8_max_rune = 0x10FFFF,  // maximum valid Unicode code point
    utf8_utf_max = 4,          // maximum number of bytes of a UTF-8 encoded Unicode character
};

// utf8_full_rune reports whether the bytes in p begin with a full UTF-8 encoding
// of a rune. An invalid encoding is considered a full rune since it will
// convert as a width-1 error rune.
bool utf8_full_rune(so_bytes p);

// utf8_full_rune_in_string is like utf8_full_rune but its input is a string.
bool utf8_full_rune_in_string(so_string s);

// utf8_decode_rune unpacks the first UTF-8 encoding in p and returns the rune.
// It stores the width in bytes in size (if not NULL). If p is empty it
// returns utf8_rune_error with size 0. Otherwise, if the encoding is invalid, it
// returns utf8_rune_error with size 1. Both are impossible results for correct,
// non-empty UTF-8.
//
// An encoding is invalid if it is incorrect UTF-8, encodes a rune that is
// out of range, or is not the shortest possible UTF-8 encoding for the
// value. No other validation is performed.
so_rune utf8_decode_rune(so_bytes p, so_int* size);

// utf8_decode_rune_in_string is like utf8_decode_rune but its input is a
// string.
so_rune utf8_decode_rune_in_string(so_string s, so_int* size);

// utf8_decode_last_rune unpacks the last UTF-8 encoding in p and returns the rune.
// It stores the width in bytes in size (if not NULL). If p is empty it
// returns utf8_rune_error with size 0. Otherwise, if the encoding is invalid, it
// returns utf8_rune_error with size 1.
so_rune utf8_decode_last_rune(so_bytes p, so_int* size);

// utf8_decode_last_rune_in_string is like utf8_decode_last_rune but its
// input is a string.
so_rune utf8_decode_last_rune_in_string(so_string s, so_int* size);

// utf8_rune_len returns the number of bytes in the UTF-8 encoding of the rune.
// It returns -1 if the rune is not a valid value to encode in UTF-8.
so_int utf8_rune_len(so_rune r);

// utf8_encode_rune writes into p (which must be large enough) the UTF-8 encoding
// of the rune. If the rune is out of range, it writes the encoding of
// utf8_rune_error. It returns the number of bytes written. It panics if p is too
// short.
so_int utf8_encode_rune(so_bytes p, so_rune r);

// utf8_append_rune appends the UTF-8 encoding of r to the end of p and returns
// the extended slice. If the rune is out of range, it appends the encoding
// of utf8_rune_error. It never allocates: it panics if p has no room.
so_bytes utf8_append_rune(so_bytes p, so_rune r);

// utf8_rune_count returns the number of runes in p. Erroneous and short encodings
// are treated as single runes of width 1 byte.
so_int utf8_rune_count(so_bytes p);

// utf8_rune_count_in_string is like utf8_rune_count but its input is a
// string.
so_int utf8_rune_count_in_string(so_string s);

// utf8_rune_start reports whether the byte could be the first byte of an encoded,
// possibly invalid rune. Second and subsequent bytes always have the top two
// bits set to 10.
static inline bool utf8_rune_start(so_byte b) {
    return (b & 0xC0) != 0x80;
}

// utf8_valid reports whether p consists entirely of valid UTF-8-encoded runes.
bool utf8_valid(so_bytes p);

// utf8_valid_string reports whether s consists entirely of valid
// UTF-8-encoded runes.
bool utf8_valid_string(so_string s);

// utf8_valid_rune reports whether r can be legally encoded as UTF-8.
// Code points that are out of range or a surrogate half are illegal.
bool utf8_valid_rune(so_rune r);
