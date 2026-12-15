// Package slices provides functions for slices of any type.
// Ported from Go's slices.
//
// The functions are macros that take any slice type (a struct with data, len,
// and cap fields, see so_define_slice) and evaluate their arguments once.
// The work is done by untyped functions that take the elements' address,
// count, and size.
//
// Functions without the _func suffix need an ordered element type (see the
// cmp package); other types are a compile error. Functions with the _func
// suffix take a cmp_func that compares two elements by pointer.
#pragma once

#include "so/builtin/builtin.h"
#include "so/cmp/cmp.h"

// --- Sorting ---

// slices_sort sorts a slice of an ordered type in ascending order.
// For floating-point numbers, NaNs are ordered before other values.
// The sort is not guaranteed to be stable.
#define slices_sort(s) ({                                            \
    __auto_type so__s = (s);                                         \
    slices__sort(so__s.data, so__s.len, (so_int)sizeof(*so__s.data), \
                 cmp_func_for(__typeof__(*so__s.data)));             \
})

// slices_sort_func sorts the slice s in ascending order as determined by the
// cmp function. The sort is not guaranteed to be stable.
//
// cmp must be a strict weak ordering: it returns a negative number when
// a < b, a positive number when a > b, and zero when a == b or a and b are
// incomparable. See https://en.wikipedia.org/wiki/Weak_ordering#Strict_weak_orderings.
#define slices_sort_func(s, cmp) ({                                          \
    __auto_type so__s = (s);                                                 \
    slices__sort(so__s.data, so__s.len, (so_int)sizeof(*so__s.data), (cmp)); \
})

// slices_sort_stable_func sorts the slice s while keeping the original order
// of equal elements, using cmp to compare elements like slices_sort_func.
#define slices_sort_stable_func(s, cmp) ({                                          \
    __auto_type so__s = (s);                                                        \
    slices__sort_stable(so__s.data, so__s.len, (so_int)sizeof(*so__s.data), (cmp)); \
})

// slices_is_sorted reports whether a slice of an ordered type is sorted in
// ascending order.
#define slices_is_sorted(s) ({                                            \
    __auto_type so__s = (s);                                              \
    slices__is_sorted(so__s.data, so__s.len, (so_int)sizeof(*so__s.data), \
                      cmp_func_for(__typeof__(*so__s.data)));             \
})

// slices_is_sorted_func reports whether the slice s is sorted in ascending
// order, with cmp as the comparison function as defined by slices_sort_func.
#define slices_is_sorted_func(s, cmp) ({                                          \
    __auto_type so__s = (s);                                                      \
    slices__is_sorted(so__s.data, so__s.len, (so_int)sizeof(*so__s.data), (cmp)); \
})

// --- Minimum and maximum ---

// slices_min returns the minimal value in a slice of an ordered type.
// It panics if the slice is empty. For floating-point numbers, slices_min
// propagates NaNs (any NaN value in s forces the result to be NaN), and
// -0.0 is less than 0.0.
#define slices_min(s) ({                                                             \
    __auto_type so__s = (s);                                                         \
    so__s.data[slices__min_index(so__s.data, so__s.len, (so_int)sizeof(*so__s.data), \
                                 slices__min_func_for(__typeof__(*so__s.data)))];    \
})

// slices_min_func returns the minimal value in s, using cmp to compare
// elements. It panics if s is empty. If there is more than one minimal
// element according to cmp, slices_min_func returns the first one.
#define slices_min_func(s, cmp) ({                                                            \
    __auto_type so__s = (s);                                                                  \
    so__s.data[slices__min_index(so__s.data, so__s.len, (so_int)sizeof(*so__s.data), (cmp))]; \
})

// slices_max returns the maximal value in a slice of an ordered type.
// It panics if the slice is empty. For floating-point numbers, slices_max
// propagates NaNs (any NaN value in s forces the result to be NaN), and
// 0.0 is greater than -0.0.
#define slices_max(s) ({                                                             \
    __auto_type so__s = (s);                                                         \
    so__s.data[slices__max_index(so__s.data, so__s.len, (so_int)sizeof(*so__s.data), \
                                 slices__max_func_for(__typeof__(*so__s.data)))];    \
})

// slices_max_func returns the maximal value in s, using cmp to compare
// elements. It panics if s is empty. If there is more than one maximal
// element according to cmp, slices_max_func returns the first one.
#define slices_max_func(s, cmp) ({                                                            \
    __auto_type so__s = (s);                                                                  \
    so__s.data[slices__max_index(so__s.data, so__s.len, (so_int)sizeof(*so__s.data), (cmp))]; \
})

// --- Internals used by the macros ---

void slices__sort(void* data, so_int len, so_int size, cmp_func cmp);
void slices__sort_stable(void* data, so_int len, so_int size, cmp_func cmp);
bool slices__is_sorted(const void* data, so_int len, so_int size, cmp_func cmp);

// slices__min_index and slices__max_index return the index of the first
// minimal (maximal) element. They panic if len is 0.
so_int slices__min_index(const void* data, so_int len, so_int size, cmp_func cmp);
so_int slices__max_index(const void* data, so_int len, so_int size, cmp_func cmp);

// Go's min and max builtins order floats differently from cmp_compare:
// a NaN wins over any number, and -0.0 is less than 0.0. These comparators
// implement that order for min and max respectively.
int slices__min_float(const void* a, const void* b);
int slices__min_double(const void* a, const void* b);
int slices__max_float(const void* a, const void* b);
int slices__max_double(const void* a, const void* b);

#define slices__min_func_for(T)     \
    _Generic((T){0},                \
        float: slices__min_float,   \
        double: slices__min_double, \
        default: cmp_func_for(T))

#define slices__max_func_for(T)     \
    _Generic((T){0},                \
        float: slices__max_float,   \
        double: slices__max_double, \
        default: cmp_func_for(T))
