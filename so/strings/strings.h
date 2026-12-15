// Package strings implements simple functions to manipulate UTF-8 encoded
// strings. Ported from Go's strings.
//
// Trim, cut and the substring iterators (split_seq and friends) return
// views of the input. They never allocate.
//
// Functions that take an allocator (clone, repeat, etc.) always return
// a newly allocated string, even when it equals the input. The caller
// owns it and frees it with mem_delete_string.
//
// The _func functions take a plain function pointer, such as unicode_is_space.
#pragma once

#include "so/builtin/builtin.h"
#include "so/io/io.h"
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

// --- Iterators ---

// strings_seq is a single-use iterator over substrings of a string, created
// by strings_split_seq and the functions below. strings_seq_next yields the
// substrings in turn:
//
//	strings_seq it = strings_split_seq(s, so_str(","));
//	so_string part;
//	while (strings_seq_next(&it, &part)) { ... }
//
// The substrings are views of the input; the iterator never allocates.
// Its fields are private.
typedef struct strings_seq {
    int kind;
    so_string rest;
    so_string sep;
    bool (*f)(so_rune);
    bool done;
} strings_seq;

// strings_seq_next sets part (if not NULL) to the next substring and reports
// whether there was one. Once it returns false, it keeps returning false.
bool strings_seq_next(strings_seq* it, so_string* part);

// strings_split_seq returns an iterator over all substrings of s separated
// by sep. If s does not contain sep and sep is not empty, it yields s alone.
// If sep is empty, it splits after each UTF-8 sequence. If both s and sep
// are empty, it yields nothing.
strings_seq strings_split_seq(so_string s, so_string sep);

// strings_split_after_seq returns an iterator over substrings of s split
// after each instance of sep. The substrings include sep. Otherwise it is
// like strings_split_seq.
strings_seq strings_split_after_seq(so_string s, so_string sep);

// strings_fields_seq returns an iterator over substrings of s split around
// runs of whitespace characters, as defined by unicode_is_space. If s
// contains only white space, it yields nothing.
strings_seq strings_fields_seq(so_string s);

// strings_fields_func_seq returns an iterator over substrings of s split
// around runs of Unicode code points satisfying f(c). If all code points in
// s satisfy f(c), or s is empty, it yields nothing.
strings_seq strings_fields_func_seq(so_string s, bool (*f)(so_rune));

// strings_lines returns an iterator over the newline-terminated lines in s.
// The lines include their terminating newlines. If s is empty, it yields no
// lines at all. If s does not end in a newline, the final line does not end
// in a newline.
strings_seq strings_lines(so_string s);

// strings_rune_seq is a single-use iterator over the runes of a string,
// created by strings_runes_seq:
//
//	strings_rune_seq it = strings_runes_seq(s);
//	so_int i;
//	so_rune r;
//	while (strings_rune_seq_next(&it, &i, &r)) { ... }
//
// Its fields are private.
typedef struct strings_rune_seq {
    so_string s;
    so_int i;
} strings_rune_seq;

// strings_runes_seq returns an iterator over the runes of s.
strings_rune_seq strings_runes_seq(so_string s);

// strings_rune_seq_next sets i (if not NULL) to the byte offset of the next
// rune in the string and r (if not NULL) to the rune itself, and reports
// whether there was one. An invalid UTF-8 byte yields utf8_rune_error and
// advances by one byte. Once it returns false, it keeps returning false.
bool strings_rune_seq_next(strings_rune_seq* it, so_int* i, so_rune* r);

// --- Builder ---

// strings_builder builds a string using the strings_builder_write
// functions, with as little copying as possible. Get the result with
// strings_builder_string (a view) or strings_builder_take (an owned
// string). Its fields are private. Do not copy a builder that has a buffer.
//
// The zero value is a fixed builder with no buffer, so its first write
// panics. Use strings_new_builder or strings_fixed_builder instead.
typedef struct strings_builder {
    mem_allocator* a;
    so_bytes buf;
} strings_builder;

// strings_new_builder returns an empty builder that allocates its buffer
// with a. Free the buffer with strings_builder_free, or take it with
// strings_builder_take.
strings_builder strings_new_builder(mem_allocator* a);

// strings_fixed_builder returns a builder that writes into buf, starting at
// its beginning and using its full capacity. The builder never allocates,
// so a write that doesn't fit panics. It doesn't own buf: freeing the
// builder only resets it, and strings_builder_take panics.
strings_builder strings_fixed_builder(so_bytes buf);

// strings_builder_string returns a view of the accumulated string. It is
// valid until the next write, grow, reset, free or take.
so_string strings_builder_string(const strings_builder* b);

// strings_builder_len returns the number of accumulated bytes;
// strings_builder_len(b) == strings_builder_string(b).len.
so_int strings_builder_len(const strings_builder* b);

// strings_builder_cap returns the capacity of the builder's buffer. It is
// the total space allocated for the string being built and includes any
// bytes already written.
so_int strings_builder_cap(const strings_builder* b);

// strings_builder_reset resets the builder to be empty without freeing the
// buffer.
void strings_builder_reset(strings_builder* b);

// strings_builder_free frees the buffer and resets the builder. After free,
// the builder can be reused with new writes.
void strings_builder_free(strings_builder* b);

// strings_builder_grow grows the builder's capacity, if necessary, to
// guarantee space for another n bytes. After strings_builder_grow(b, n), at
// least n bytes can be written to b without another allocation. It panics
// if n is negative.
void strings_builder_grow(strings_builder* b, so_int n);

// strings_builder_write appends the contents of p to the builder's buffer.
void strings_builder_write(strings_builder* b, so_bytes p);

// strings_builder_write_string appends the contents of s to the builder's
// buffer.
void strings_builder_write_string(strings_builder* b, so_string s);

// strings_builder_write_byte appends the byte c to the builder's buffer.
void strings_builder_write_byte(strings_builder* b, so_byte c);

// strings_builder_write_rune appends the UTF-8 encoding of Unicode code
// point r to the builder's buffer.
void strings_builder_write_rune(strings_builder* b, so_rune r);

// strings_builder_take returns the accumulated string and leaves the
// builder empty, without a buffer. The returned string is allocated; the
// caller owns it. It panics on a fixed builder.
so_string strings_builder_take(strings_builder* b);

// strings_builder_as_writer returns b as an io_writer. Its write method
// appends p to b's buffer and never fails. b must outlive the writer.
io_writer strings_builder_as_writer(strings_builder* b);

// --- Reader ---

// strings_reader reads from a string. Its fields are private.
//
// The zero value operates like a reader of an empty string.
typedef struct strings_reader {
    so_string s;
    int64_t i;         // current reading index
    so_int prev_rune;  // index of previous rune; or < 0
} strings_reader;

// strings_new_reader returns a new reader reading from s.
strings_reader strings_new_reader(so_string s);

// strings_reader_reset resets the reader to be reading from s.
void strings_reader_reset(strings_reader* r, so_string s);

// strings_reader_len returns the number of bytes of the unread portion of
// the string.
so_int strings_reader_len(const strings_reader* r);

// strings_reader_size returns the original length of the underlying string.
// It is the number of bytes available for reading via strings_reader_read_at.
// The returned value is always the same and is not affected by calls to any
// other function.
int64_t strings_reader_size(const strings_reader* r);

// strings_reader_read reads up to b.len bytes into b and stores the number
// of bytes read in n (if not NULL). At the end of the string it returns
// io_eof.
so_error* strings_reader_read(strings_reader* r, so_bytes b, so_int* n);

// strings_reader_read_at reads up to b.len bytes into b, starting at offset
// off in the string, and stores the number of bytes read in n (if not NULL).
// It returns io_eof if fewer than b.len bytes were read, and io_err_offset
// if off is negative. It does not change the reader's state.
so_error* strings_reader_read_at(const strings_reader* r, so_bytes b, int64_t off, so_int* n);

// strings_reader_read_byte reads the next byte into c (if not NULL). At the
// end of the string it returns io_eof.
so_error* strings_reader_read_byte(strings_reader* r, so_byte* c);

// strings_reader_unread_byte steps back one byte. It returns io_err_unread
// at the beginning of the string.
so_error* strings_reader_unread_byte(strings_reader* r);

// strings_reader_read_rune reads the next UTF-8 encoded code point into ch
// and stores its size in bytes in size (both if not NULL). An invalid
// encoding reads as utf8_rune_error with size 1. At the end of the string it
// returns io_eof.
so_error* strings_reader_read_rune(strings_reader* r, so_rune* ch, so_int* size);

// strings_reader_unread_rune steps back one rune. It returns io_err_unread
// unless the previous operation was a successful strings_reader_read_rune.
so_error* strings_reader_unread_rune(strings_reader* r);

// strings_reader_seek sets the offset for the next read to offset,
// interpreted according to whence (io_seek_start, io_seek_current, or
// io_seek_end), and stores the new offset in abs (if not NULL). It returns
// io_err_whence for an unknown whence and io_err_offset if the new offset
// would be negative. Seeking past the end is allowed: reads then return
// io_eof.
so_error* strings_reader_seek(strings_reader* r, int64_t offset, so_int whence, int64_t* abs);

// strings_reader_write_to writes the unread portion of the string to w until
// there's no more data or an error occurs, and stores the number of bytes
// written in n (if not NULL). It returns io_err_short_write if w wrote fewer
// bytes without an error.
so_error* strings_reader_write_to(strings_reader* r, io_writer w, int64_t* n);

// strings_reader_as_reader returns r as an io_reader. r must outlive the
// reader.
io_reader strings_reader_as_reader(strings_reader* r);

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

// strings_map returns a copy of the string s with all its characters
// modified according to the mapping function. If mapping returns a negative
// value, the character is dropped from the string with no replacement.
// Invalid UTF-8 bytes are passed to mapping as utf8_rune_error, one at a
// time. The returned string is allocated; the caller owns it.
so_string strings_map(mem_allocator* a, so_rune (*mapping)(so_rune), so_string s);

// strings_to_upper returns s with all Unicode letters mapped to their upper
// case. The returned string is allocated; the caller owns it.
so_string strings_to_upper(mem_allocator* a, so_string s);

// strings_to_lower returns s with all Unicode letters mapped to their lower
// case. The returned string is allocated; the caller owns it.
so_string strings_to_lower(mem_allocator* a, so_string s);

// strings_to_title returns a copy of the string s with all Unicode letters
// mapped to their Unicode title case. The returned string is allocated; the
// caller owns it.
so_string strings_to_title(mem_allocator* a, so_string s);
