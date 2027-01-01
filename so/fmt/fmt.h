// Package fmt implements formatted output with functions analogous to C's
// printf, using Go's verbs.
//
// The variadic macros wrap each argument automatically using fmt_val (up to
// 16 arguments):
//
//	fmt_printf("%d items in %s\n", n, name);
//
// Explicit constructors (fmt_int, fmt_str, fmt_ptr, etc.) also work;
// use fmt_ptr for typed pointers or to format a char* as an address:
// 
//	fmt_printf("size = %d, addr = %p\n", fmt_int(sizeof(p)), fmt_ptr(&p));
//
// A verb that doesn't suit the argument's kind prints an error (see below).
//
// The print and println families format each argument with %v:
//
//	fmt_println("x =", x);  // x = 42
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
// Floating-point (fmt_float):
//
//	%b	decimalless scientific notation with exponent a power of two,
//		e.g. -123456p-78
//	%e	scientific notation, e.g. -1.234456e+78
//	%E	scientific notation, e.g. -1.234456E+78
//	%f	decimal point but no exponent, e.g. 123.456
//	%F	synonym for %f
//	%g	%e for large exponents, %f otherwise
//	%G	%E for large exponents, %F otherwise
//	%x	hexadecimal notation (with decimal power of two exponent),
//		e.g. -0x1.23abcp+20
//	%X	upper-case hexadecimal notation, e.g. -0X1.23ABCP+20
//
// The default precision is the smallest number of digits necessary to
// represent the value uniquely, except for %e, %f and %F, where it is 6.
// For %g and %G, the precision is the maximum number of significant digits
// (trailing zeros are removed). The '#' flag keeps the decimal point and,
// for %g and %G, trailing zeros.
//
// String (fmt_str, fmt_cstr) and error (fmt_err, its message):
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
// The default format for %v is %t for booleans, %d for integers, %g for floats,
// %s for strings and errors, and %p for pointers (<nil> for NULL).
//
// Width is an optional decimal with precision after a period ("%8.3d"),
// or '*' to take them from the next argument, which must be an integer.
// The flags are '+', '-', '#', ' ' and '0'. An explicit index "%[n]d"
// (one-based) selects the argument to format.
//
// Not supported: complex numbers, %q, %T and %w, and the Go-syntax %#v
// (the '#' flag is ignored with %v).
//
// # Format errors
//
// An invalid argument for a verb prints a description of the problem:
//
//	Wrong kind or unknown verb: %!verb(kind=value)
//		fmt_printf("%d", fmt_cstr("hi"))  -> %!d(string=hi)
//	Too few arguments: %!verb(MISSING)
//		fmt_printf("hi%d")                -> hi%!d(MISSING)
//	Too many arguments: %!(EXTRA kind=value, ...)
//		fmt_printf("hi", fmt_cstr("guy")) -> hi%!(EXTRA string=guy)
//	Non-int for width or precision: %!(BADWIDTH) or %!(BADPREC)
//	Invalid or invalid use of argument index: %!verb(BADINDEX)
//	Missing verb at the end: %!(NOVERB)
//
// The kind names are int, uint, float64, string, bool, pointer and error.
#pragma once
#include "so/builtin/builtin.h"
#include "so/io/io.h"

// fmt_kind is the kind of value a fmt_arg holds.
typedef enum fmt_kind {
    fmt_kind_int = 1,
    fmt_kind_uint,
    fmt_kind_float,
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
        double f;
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

// fmt_float wraps a double.
static inline fmt_arg fmt_float(double v) {
    return (fmt_arg){.kind = fmt_kind_float, .f = v};
}

// fmt_str wraps a string. For a byte slice, use fmt_str(so_bytes_string(b)).
static inline fmt_arg fmt_str(so_string v) {
    return (fmt_arg){.kind = fmt_kind_string, .s = v};
}

// fmt_cstr wraps a NUL-terminated C string, which must not be NULL.
static inline fmt_arg fmt_cstr(const char* v) {
    so_assert(v != NULL, "fmt_cstr: null string");
    return fmt_str(so_make_string(v));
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

// fmt__arg_self returns v unchanged; used by fmt_val for fmt_arg values.
static inline fmt_arg fmt__arg_self(fmt_arg v) {
    return v;
}

// fmt__arg_bytes wraps a byte slice as a string; used by fmt_val.
static inline fmt_arg fmt__arg_bytes(so_bytes v) {
    return fmt_str(so_bytes_string(v));
}

// fmt_val wraps v into a fmt_arg according to its C type. It accepts bool,
// standard signed and unsigned integers, float, double, so_string, so_bytes,
// char*, const char*, so_error*, void*, const void*, and fmt_arg (passed
// through unchanged). Any other type is a compile error.
//
// In C11, true, false, and comparison expressions have type int, not bool;
// use fmt_bool for them (bool variables and bool-returning functions work
// directly).
#define fmt_val(v) \
    _Generic((v), \
        fmt_arg: fmt__arg_self, \
        _Bool: fmt_bool, \
        char: fmt_int, \
        signed char: fmt_int, \
        short: fmt_int, \
        int: fmt_int, \
        long: fmt_int, \
        long long: fmt_int, \
        unsigned char: fmt_uint, \
        unsigned short: fmt_uint, \
        unsigned int: fmt_uint, \
        unsigned long: fmt_uint, \
        unsigned long long: fmt_uint, \
        float: fmt_float, \
        double: fmt_float, \
        so_string: fmt_str, \
        so_bytes: fmt__arg_bytes, \
        char*: fmt_cstr, \
        const char*: fmt_cstr, \
        so_error*: fmt_err, \
        void*: fmt_ptr, \
        const void*: fmt_ptr)(v)

#define fmt__cat2(a, b) a##b
#define fmt__cat(a, b) fmt__cat2(a, b)
#define fmt__pick(_0, _1, _2, _3, _4, _5, _6, _7, _8, _9, _10, _11, _12, _13, _14, _15, _16, n, ...) n
#define fmt__nargs(...) fmt__pick(_, ##__VA_ARGS__, 16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0)

#define fmt__map_0()
#define fmt__map_1(a) fmt_val(a)
#define fmt__map_2(a, ...) fmt_val(a), fmt__map_1(__VA_ARGS__)
#define fmt__map_3(a, ...) fmt_val(a), fmt__map_2(__VA_ARGS__)
#define fmt__map_4(a, ...) fmt_val(a), fmt__map_3(__VA_ARGS__)
#define fmt__map_5(a, ...) fmt_val(a), fmt__map_4(__VA_ARGS__)
#define fmt__map_6(a, ...) fmt_val(a), fmt__map_5(__VA_ARGS__)
#define fmt__map_7(a, ...) fmt_val(a), fmt__map_6(__VA_ARGS__)
#define fmt__map_8(a, ...) fmt_val(a), fmt__map_7(__VA_ARGS__)
#define fmt__map_9(a, ...) fmt_val(a), fmt__map_8(__VA_ARGS__)
#define fmt__map_10(a, ...) fmt_val(a), fmt__map_9(__VA_ARGS__)
#define fmt__map_11(a, ...) fmt_val(a), fmt__map_10(__VA_ARGS__)
#define fmt__map_12(a, ...) fmt_val(a), fmt__map_11(__VA_ARGS__)
#define fmt__map_13(a, ...) fmt_val(a), fmt__map_12(__VA_ARGS__)
#define fmt__map_14(a, ...) fmt_val(a), fmt__map_13(__VA_ARGS__)
#define fmt__map_15(a, ...) fmt_val(a), fmt__map_14(__VA_ARGS__)
#define fmt__map_16(a, ...) fmt_val(a), fmt__map_15(__VA_ARGS__)

#define fmt__args_n(n, ...) ((fmt_args){(fmt_arg[]){fmt__cat(fmt__map_, n)(__VA_ARGS__)}, (n), (n)})

// fmt_args_of makes a fmt_args from up to 16 values, wrapping each with
// fmt_val and evaluating each once.
#define fmt_args_of(...) fmt__args_n(fmt__nargs(__VA_ARGS__), ##__VA_ARGS__)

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

// fmt_print formats its arguments with %v and writes to the standard
// output. Spaces are added between arguments when neither is a string.
// It returns any write error encountered.
#define fmt_print(...) fmt_vprint(fmt_args_of(__VA_ARGS__))
so_error* fmt_vprint(fmt_args args);

// fmt_fprint is like fmt_print, but writes to w.
#define fmt_fprint(w, ...) fmt_vfprint(w, fmt_args_of(__VA_ARGS__))
so_error* fmt_vfprint(io_writer w, fmt_args args);

// fmt_sprint is like fmt_print, but writes into buf like fmt_sprintf.
#define fmt_sprint(buf, ...) fmt_vsprint(buf, fmt_args_of(__VA_ARGS__))
so_string fmt_vsprint(so_bytes buf, fmt_args args);

// fmt_println formats its arguments with %v and writes to the standard
// output. Spaces are always added between arguments and a newline is
// appended. It returns any write error encountered.
#define fmt_println(...) fmt_vprintln(fmt_args_of(__VA_ARGS__))
so_error* fmt_vprintln(fmt_args args);

// fmt_fprintln is like fmt_println, but writes to w.
#define fmt_fprintln(w, ...) fmt_vfprintln(w, fmt_args_of(__VA_ARGS__))
so_error* fmt_vfprintln(io_writer w, fmt_args args);

// fmt_sprintln is like fmt_println, but writes into buf like fmt_sprintf.
#define fmt_sprintln(buf, ...) fmt_vsprintln(buf, fmt_args_of(__VA_ARGS__))
so_string fmt_vsprintln(so_bytes buf, fmt_args args);
