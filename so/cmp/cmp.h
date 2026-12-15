// Package cmp provides functions for comparing ordered values.
// Ported from Go's cmp.
//
// The ordered types are the standard integer types (char, signed and
// unsigned char, short, int, long, long long, and their unsigned
// counterparts), float, double, and so_string. A typedef of an ordered type
// (int32_t, so_int, so_byte, ...) is ordered too. Using any other type is a
// compile error.
//
// For floating-point types, a NaN is less than any non-NaN, a NaN equals a
// NaN, and -0.0 equals 0.0. Strings compare bytewise.
#pragma once

#include "so/builtin/builtin.h"

// cmp_func compares the values a and b point to. It returns a negative number
// when *a < *b, a positive number when *a > *b, and zero when they are equal.
// It has the same signature as a qsort comparator.
typedef int (*cmp_func)(const void* a, const void* b);

// cmp_func_for returns the cmp_func for the ordered type T. The function
// returns -1, 0, or +1, like cmp_compare.
#define cmp_func_for(T)                  \
    _Generic((T){0},                     \
        char: cmp__char,                 \
        signed char: cmp__schar,         \
        unsigned char: cmp__uchar,       \
        short: cmp__short,               \
        unsigned short: cmp__ushort,     \
        int: cmp__int,                   \
        unsigned int: cmp__uint,         \
        long: cmp__long,                 \
        unsigned long: cmp__ulong,       \
        long long: cmp__llong,           \
        unsigned long long: cmp__ullong, \
        float: cmp__float,               \
        double: cmp__double,             \
        so_string: cmp__string)

// cmp_compare returns
//
//	-1 if x is less than y,
//	 0 if x equals y,
//	+1 if x is greater than y.
//
// x must be of an ordered type. y is converted to the type of x, so
// cmp_compare(s.len, 0) works. Each argument is evaluated once.
#define cmp_compare(x, y) ({                                                    \
    __auto_type cmp_compare__x = (x);                                           \
    __typeof__(cmp_compare__x) cmp_compare__y = (y);                            \
    cmp_func_for(__typeof__(cmp_compare__x))(&cmp_compare__x, &cmp_compare__y); \
})

// cmp_less reports whether x is less than y. The rules for the arguments are
// the same as for cmp_compare.
#define cmp_less(x, y) (cmp_compare(x, y) < 0)

// --- Internals used by the macros ---

static inline int cmp__char(const void* a, const void* b) {
    char x = *(const char*)a, y = *(const char*)b;
    return (x > y) - (x < y);
}

static inline int cmp__schar(const void* a, const void* b) {
    signed char x = *(const signed char*)a, y = *(const signed char*)b;
    return (x > y) - (x < y);
}

static inline int cmp__uchar(const void* a, const void* b) {
    unsigned char x = *(const unsigned char*)a, y = *(const unsigned char*)b;
    return (x > y) - (x < y);
}

static inline int cmp__short(const void* a, const void* b) {
    short x = *(const short*)a, y = *(const short*)b;
    return (x > y) - (x < y);
}

static inline int cmp__ushort(const void* a, const void* b) {
    unsigned short x = *(const unsigned short*)a, y = *(const unsigned short*)b;
    return (x > y) - (x < y);
}

static inline int cmp__int(const void* a, const void* b) {
    int x = *(const int*)a, y = *(const int*)b;
    return (x > y) - (x < y);
}

static inline int cmp__uint(const void* a, const void* b) {
    unsigned int x = *(const unsigned int*)a, y = *(const unsigned int*)b;
    return (x > y) - (x < y);
}

static inline int cmp__long(const void* a, const void* b) {
    long x = *(const long*)a, y = *(const long*)b;
    return (x > y) - (x < y);
}

static inline int cmp__ulong(const void* a, const void* b) {
    unsigned long x = *(const unsigned long*)a, y = *(const unsigned long*)b;
    return (x > y) - (x < y);
}

static inline int cmp__llong(const void* a, const void* b) {
    long long x = *(const long long*)a, y = *(const long long*)b;
    return (x > y) - (x < y);
}

static inline int cmp__ullong(const void* a, const void* b) {
    unsigned long long x = *(const unsigned long long*)a, y = *(const unsigned long long*)b;
    return (x > y) - (x < y);
}

// A NaN sorts before any non-NaN and equals another NaN.
static inline int cmp__float(const void* a, const void* b) {
    float x = *(const float*)a, y = *(const float*)b;
    bool xnan = x != x, ynan = y != y;
    if (xnan || ynan) return ynan - xnan;
    return (x > y) - (x < y);
}

// A NaN sorts before any non-NaN and equals another NaN.
static inline int cmp__double(const void* a, const void* b) {
    double x = *(const double*)a, y = *(const double*)b;
    bool xnan = x != x, ynan = y != y;
    if (xnan || ynan) return ynan - xnan;
    return (x > y) - (x < y);
}

static inline int cmp__string(const void* a, const void* b) {
    so_string x = *(const so_string*)a, y = *(const so_string*)b;
    so_int n = x.len < y.len ? x.len : y.len;
    // An empty string may have a NULL data pointer, and memcmp rejects one.
    int c = n > 0 ? memcmp(x.data, y.data, (size_t)n) : 0;
    if (c != 0) return c < 0 ? -1 : +1;
    return (x.len > y.len) - (x.len < y.len);
}
