// Package fmt implements formatted output with functions analogous to C's
// printf, using Go's verbs and producing the bytes Go produces.
//
// C variadic arguments carry no types, so every argument is wrapped in a
// fmt_arg that records its kind:
//
//	fmt_printf("%d items in %s\n", fmt_int(n), fmt_str(name));
//
// A verb that doesn't suit the argument's kind prints an error instead of
// undefined behavior, as in Go (see below).
//
// # Verbs
//
// General:
//
//	%v	the value in a default format
//	%%	a literal percent sign; consumes no value
//
// Boolean (fmt_bool):
//
//	%t	the word true or false
//
// Integer (fmt_int, fmt_uint):
//
//	%b	base 2
//	%c	the character represented by the corresponding Unicode code point
//	%d	base 10
//	%o	base 8
//	%O	base 8 with 0o prefix
//	%x	base 16, with lower-case letters for a-f
//	%X	base 16, with upper-case letters for A-F
//	%U	Unicode format: U+1234; same as "U+%04X"
//
// String (fmt_str) and error (fmt_err, its message):
//
//	%s	the uninterpreted bytes of the string
//	%x	base 16, lower-case, two characters per byte
//	%X	base 16, upper-case, two characters per byte
//
// Pointer (fmt_ptr):
//
//	%p	base 16 notation, with leading 0x
//	%b, %d, %o, %x and %X also work, formatting the address as an integer.
//
// The default format for %v is %t for booleans, %d for integers, %s for
// strings and errors, and %p for pointers (<nil> for NULL).
//
// Width is an optional decimal with precision after a period ("%8.3d"),
// or '*' to take them from the next argument, which must be an integer.
// The flags are '+', '-', '#', ' ' and '0'. An explicit index "%[n]d"
// (one-based) selects the argument to format.
//
// Not supported: floats (yet), %q, %T and %w, and the Go-syntax %#v
// (the '#' flag is ignored with %v).
//
// # Format errors
//
// An invalid argument for a verb prints a description of the problem:
//
//	Wrong kind or unknown verb: %!verb(kind=value)
//		fmt_printf("%d", fmt_str(so_str("hi")))  -> %!d(string=hi)
//	Too few arguments: %!verb(MISSING)
//		fmt_printf("hi%d")                       -> hi%!d(MISSING)
//	Too many arguments: %!(EXTRA kind=value, ...)
//		fmt_printf("hi", fmt_str(so_str("guy"))) -> hi%!(EXTRA string=guy)
//	Non-int for width or precision: %!(BADWIDTH) or %!(BADPREC)
//	Invalid or invalid use of argument index: %!verb(BADINDEX)
//	Missing verb at the end: %!(NOVERB)
//
// The kind names are int, uint, string, bool, pointer and error.
#pragma once
#include "so/builtin/builtin.h"
#include "so/io/io.h"

// fmt_kind is the kind of value a fmt_arg holds.
typedef enum fmt_kind {
    fmt_kind_int = 1,
    fmt_kind_uint,
    fmt_kind_string,
    fmt_kind_bool,
    fmt_kind_ptr,
    fmt_kind_error,
} fmt_kind;

// fmt_arg is one argument of a print call, created with fmt_int, fmt_str
// and the other constructors below.
typedef struct fmt_arg {
    fmt_kind kind;
    union {
        int64_t i;
        uint64_t u;
        so_string s;
        bool b;
        const void* p;
        so_error* e;
    };
} fmt_arg;

// fmt_args is a list of arguments, as taken by the fmt_v* functions.
so_define_slice(fmt_args, fmt_arg);

// fmt_int wraps a signed integer. It is also the kind for runes (%c, %U).
static inline fmt_arg fmt_int(int64_t v) {
    return (fmt_arg){.kind = fmt_kind_int, .i = v};
}

// fmt_uint wraps an unsigned integer.
static inline fmt_arg fmt_uint(uint64_t v) {
    return (fmt_arg){.kind = fmt_kind_uint, .u = v};
}

// fmt_str wraps a string. For a byte slice, use fmt_str(so_bytes_string(b)).
static inline fmt_arg fmt_str(so_string v) {
    return (fmt_arg){.kind = fmt_kind_string, .s = v};
}

// fmt_bool wraps a boolean.
static inline fmt_arg fmt_bool(bool v) {
    return (fmt_arg){.kind = fmt_kind_bool, .b = v};
}

// fmt_ptr wraps a pointer.
static inline fmt_arg fmt_ptr(const void* v) {
    return (fmt_arg){.kind = fmt_kind_ptr, .p = v};
}

// fmt_err wraps an error, which formats as its message. A NULL error
// formats as <nil> with %v.
static inline fmt_arg fmt_err(so_error* v) {
    return (fmt_arg){.kind = fmt_kind_error, .e = v};
}

// fmt_args_of makes a fmt_args from fmt_arg values, evaluating each once.
#define fmt_args_of(...) \
    ((fmt_args){(fmt_arg[]){__VA_ARGS__}, \
                (so_int)(sizeof((fmt_arg[]){__VA_ARGS__}) / sizeof(fmt_arg)), \
                (so_int)(sizeof((fmt_arg[]){__VA_ARGS__}) / sizeof(fmt_arg))})

// fmt_printf formats according to a format specifier and writes to the
// standard output (so_write_out). It returns any write error encountered.
#define fmt_printf(format, ...) fmt_vprintf(format, fmt_args_of(__VA_ARGS__))
so_error* fmt_vprintf(const char* format, fmt_args args);

// fmt_fprintf formats according to a format specifier and writes to w.
// It returns the first write error encountered; nothing is written after it.
#define fmt_fprintf(w, format, ...) fmt_vfprintf(w, format, fmt_args_of(__VA_ARGS__))
so_error* fmt_vfprintf(io_writer w, const char* format, fmt_args args);

// fmt_sprintf formats according to a format specifier into buf and
// returns the resulting string, a view of buf. If the output doesn't fit
// into buf.cap bytes, it is silently truncated.
#define fmt_sprintf(buf, format, ...) fmt_vsprintf(buf, format, fmt_args_of(__VA_ARGS__))
so_string fmt_vsprintf(so_bytes buf, const char* format, fmt_args args);
