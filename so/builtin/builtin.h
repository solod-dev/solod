// Package builtin provides the predeclared types and operations
// of the library: integers, strings, slices, errors, and panics.
// Nothing in this package allocates memory.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#if __STDC_HOSTED__
#include <string.h>
#else
#define memcmp __builtin_memcmp
#define memcpy __builtin_memcpy
#define memmove __builtin_memmove
#define memset __builtin_memset

#endif  // __STDC_HOSTED__

// --- Basic types ---

typedef uint8_t so_byte;
typedef int32_t so_rune;

// so_int is a signed, pointer-sized integer used for lengths and indices.
typedef ptrdiff_t so_int;
typedef size_t so_uint;

// --- Panics and assertions ---

// so_panic_handler handles a panic. It must not return.
typedef void (*so_panic_handler)(const char* msg, const char* file, int line);

// so_set_panic_handler installs h as the panic handler and returns the
// previous one (NULL = use default). The default handler prints the
// message and aborts the program (traps in a freestanding build).
so_panic_handler so_set_panic_handler(so_panic_handler h);

// so_panic_at calls the panic handler.
// For internal use only. Use so_panic instead.
_Noreturn void so_panic_at(const char* msg, const char* file, int line);

// so_panic aborts the program with the given message.
#define so_panic(msg) so_panic_at((msg), __FILE__, __LINE__)

// so_assert panics with msg if cond is false. Use it for contract checks at
// API boundaries. SO_NO_ASSERT removes the check, so cond must have no side
// effects.
#if defined(SO_NO_ASSERT)
#define so_assert(cond, msg) ((void)0)
#else
#define so_assert(cond, msg) ((cond) ? (void)0 : so_panic(msg))
#endif

// so_assume tells the compiler that cond is always true. It generates no
// code. For internal use only, and only for proven facts.
#define so_assume(cond) \
    do { \
        if (!(cond)) __builtin_unreachable(); \
    } while (0)

// so_write_out writes len bytes to the standard output and returns
// the number of bytes written. A hosted build writes to file descriptor 1
// without buffering. A freestanding target supplies its own definition;
// the default one drops the bytes.
so_int so_write_out(const so_byte* buf, so_int len);

// --- Arrays ---

// so_countof returns the number of elements in an array.
// It fails to compile when given a pointer.
#define so_countof(arr) \
    ((so_int)(sizeof(arr) / sizeof((arr)[0]) + \
              0 * sizeof(struct { \
                  _Static_assert(!__builtin_types_compatible_p( \
                                     __typeof__(arr), __typeof__(&(arr)[0])), \
                                 "so_countof: not an array"); \
                  int so_countof__unused; \
              })))

// --- Strings ---

// so_string is an immutable sequence of bytes, usually UTF-8.
// It is not NUL-terminated.
typedef struct so_string {
    const so_byte* data;
    so_int len;
} so_string;

// so_str creates a string from a string literal.
#define so_str(lit) ((so_string){(const so_byte*)("" lit), sizeof("" lit) - 1})

// so_make_string creates a string from a NUL-terminated C string.
// The result is a view of the original string.
static inline so_string so_make_string(const char* s) {
#if __STDC_HOSTED__
    so_int n = (so_int)strlen(s);
#else
    // Not __builtin_strlen: it may call strlen, which freestanding lacks.
    so_int n = 0;
    while (s[n] != '\0') n++;
#endif
    return (so_string){(const so_byte*)s, n};
}

// so_string_eq reports whether a and b hold the same bytes.
static inline bool so_string_eq(so_string a, so_string b) {
    return a.len == b.len && (a.len == 0 || memcmp(a.data, b.data, (size_t)a.len) == 0);
}

// so_string_slice returns s[lo:hi]. It panics if the bounds are invalid.
static inline so_string so_string_slice(so_string s, so_int lo, so_int hi) {
    so_assert(0 <= lo && lo <= hi && hi <= s.len, "so_string_slice: bounds out of range");
    // A nil string has len 0, so lo is 0 there; NULL + 0 is undefined in C.
    return (so_string){lo != 0 ? s.data + lo : s.data, hi - lo};
}

// so_string_cstr copies s into buf as a NUL-terminated C string.
// It returns false if s does not fit (needs s.len + 1 <= size) or contains a NUL byte.
static inline bool so_string_cstr(so_string s, char* buf, so_int size) {
    if (size <= 0 || s.len >= size) return false;
#if __STDC_HOSTED__
    if (s.len > 0 && memchr(s.data, 0, (size_t)s.len) != NULL) return false;
#else
    for (so_int i = 0; i < s.len; i++) {
        if (s.data[i] == 0) return false;
    }
#endif
    if (s.len > 0) memcpy(buf, s.data, (size_t)s.len);
    buf[s.len] = '\0';
    return true;
}

// --- Slices ---

// so_define_slice declares a slice type with the given name and element type.
#define so_define_slice(Name, T) \
    typedef struct Name { \
        T* data; \
        so_int len; \
        so_int cap; \
    } Name

// so_bytes is a slice of bytes.
so_define_slice(so_bytes, so_byte);

// so_strings is a slice of strings.
so_define_slice(so_strings, so_string);

// so_bytes_string returns the bytes of b as a string.
// The result is a view of the original bytes.
static inline so_string so_bytes_string(so_bytes b) {
    return (so_string){b.data, b.len};
}

// so_string_bytes returns the bytes of s as a byte slice.
// The result is a view of the original bytes.
static inline so_bytes so_string_bytes(so_string s) {
    return (so_bytes){(so_byte*)s.data, s.len, s.len};
}

// so__make_bytes validates len and cap and builds a byte slice.
// For internal use only. Use so_make_bytes or so_make_bytes_cap instead.
static inline so_bytes so__make_bytes(so_byte* data, so_int len, so_int cap) {
    so_assert(0 <= len && len <= cap, "so_make_bytes: len out of range");
    return (so_bytes){.data = data, .len = len, .cap = cap};
}

// so_make_bytes returns a zeroed byte slice of length and capacity n backed by
// a stack buffer. n must be a positive compile-time constant. The buffer is
// valid until the end of the enclosing block; do not return a view into it.
#define so_make_bytes(n) so_make_bytes_cap((n), (n))

// so_make_bytes_cap returns a zeroed byte slice of the given length and
// capacity backed by a stack buffer. capacity must be a positive compile-time
// constant. It panics if length is outside [0, capacity]. The buffer is valid
// until the end of the enclosing block; do not return a view into it.
#define so_make_bytes_cap(length, capacity) so__make_bytes((so_byte[(capacity)]){0}, (length), (capacity))

// The macros below work on any slice type (any struct with data, len, and cap
// fields). None of them allocates.

// so_make_slice returns a slice of type T that views the whole array arr
// (len = cap = number of elements), like Go's arr[:].
#define so_make_slice(T, arr) ((T){.data = (arr), .len = so_countof(arr), .cap = so_countof(arr)})

// so_at returns the element s[i] of a slice or string. It panics if i is out
// of range (SO_NO_ASSERT removes the check). The result is an lvalue, so
// so_at(s, i) = v works for slices.
#define so_at(s, i) (*({ \
    __auto_type so_at__s = (s); \
    so_int so_at__i = (i); \
    so_assert(0 <= so_at__i && so_at__i < so_at__s.len, "so_at: index out of range"); \
    so_at__s.data + so_at__i; \
}))

// so_slice returns s[lo:hi]. The result keeps the capacity after lo.
// It panics if the bounds are invalid.
#define so_slice(s, lo, hi) ({ \
    __auto_type so_slice__s = (s); \
    so_int so_slice__lo = (lo); \
    so_int so_slice__hi = (hi); \
    so_assert(0 <= so_slice__lo && so_slice__lo <= so_slice__hi && so_slice__hi <= so_slice__s.cap, \
              "so_slice: bounds out of range"); \
    if (so_slice__lo != 0) so_slice__s.data += so_slice__lo; /* NULL + 0 is undefined */ \
    so_slice__s.len = so_slice__hi - so_slice__lo; \
    so_slice__s.cap -= so_slice__lo; \
    so_slice__s; \
})

// so_append appends the values to s and returns the extended slice.
// It does not allocate, and panics if s has no free capacity.
#define so_append(s, ...) ({ \
    __auto_type so_append__s = (s); \
    __typeof__(*so_append__s.data) so_append__v[] = {__VA_ARGS__}; \
    so_int so_append__n = so_countof(so_append__v); \
    so_assert(so_append__s.cap - so_append__s.len >= so_append__n, "so_append: out of capacity"); \
    memcpy(so_append__s.data + so_append__s.len, so_append__v, sizeof(so_append__v)); \
    so_append__s.len += so_append__n; \
    so_append__s; \
})

// so_extend appends the elements of slice (or string) v to s and returns the
// extended slice, like Go's append(s, v...). It does not allocate, and panics
// if s has no free capacity.
#define so_extend(s, v) ({ \
    __auto_type so_extend__s = (s); \
    __auto_type so_extend__v = (v); \
    so_assert(so_extend__s.cap - so_extend__s.len >= so_extend__v.len, "so_extend: out of capacity"); \
    if (so_extend__v.len > 0) { \
        memmove(so_extend__s.data + so_extend__s.len, so_extend__v.data, \
                (size_t)so_extend__v.len * sizeof(*so_extend__s.data)); \
    } \
    so_extend__s.len += so_extend__v.len; \
    so_extend__s; \
})

// so_copy copies elements from src (a slice or string) into dst and returns
// the number copied, min(dst.len, src.len), like Go's copy(dst, src). The
// slices may overlap. It does not allocate and never panics.
#define so_copy(dst, src) ({ \
    __auto_type so_copy__d = (dst); \
    __auto_type so_copy__s = (src); \
    so_int so_copy__n = so_copy__d.len < so_copy__s.len ? so_copy__d.len : so_copy__s.len; \
    if (so_copy__n > 0) { \
        memmove(so_copy__d.data, so_copy__s.data, (size_t)so_copy__n * sizeof(*so_copy__d.data)); \
    } \
    so_copy__n; \
})

// --- Errors ---

// so_error is an error value. Errors are package-level sentinels, compared
// by identity. Functions return so_error*, and NULL means success.
typedef const struct so_error {
    const char* msg;
} so_error;

// errors_new initializes a package-level error:
//
//	so_error io_eof = errors_new("EOF");
#define errors_new(s) {.msg = (s)}
