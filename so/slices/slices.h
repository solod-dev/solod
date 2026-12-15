// Package slices provides functions for slices of any type.
// Ported from Go's slices.
//
// The functions are macros that take any slice type and evaluate their
// arguments once. The work is done by untyped functions that take the
// elements' address, count, and size.
//
// Functions without the _func suffix need an ordered element type (see the
// cmp package); other types are a compile error. Functions with the _func
// suffix take a cmp_func that compares two elements by pointer.
//
// slices_clone, slices_append, and slices_extend allocate with a
// mem_allocator. Free their results with mem_delete_slice.
#pragma once

#include "so/builtin/builtin.h"
#include "so/cmp/cmp.h"
#include "so/mem/mem.h"

// --- Allocating ---

// slices_clone returns a shallow copy of the slice. A nil slice clones to
// nil; any other slice clones to a new slice with cap equal to len.
// The returned slice is allocated; the caller owns it.
#define slices_clone(a, s) ({                                                          \
    mem_allocator* so__a = (a);                                                        \
    __auto_type so__cs = (s);                                                          \
    __typeof__(so__cs) so__c = {0};                                                    \
    if (so__cs.data != NULL) {                                                         \
        so__c = mem_make_slice(so__a, __typeof__(so__cs), so__cs.len, so__cs.len);     \
        if (so__cs.len > 0) {                                                          \
            memcpy(so__c.data, so__cs.data, (size_t)so__cs.len * sizeof(*so__c.data)); \
        }                                                                              \
    }                                                                                  \
    so__c;                                                                             \
})

// slices_append appends the values to s and returns the extended slice, like
// Go's append(s, values...). If s lacks capacity, it is grown by a, which
// frees the old backing array, so s must be nil or allocated by a. The values
// are copied before growing, so they may refer to elements of s.
// The returned slice is allocated; the caller owns it.
#define slices_append(a, s, ...) ({                             \
    mem_allocator* so__a = (a);                                 \
    __auto_type so__as = (s);                                   \
    __typeof__(*so__as.data) so__av[] = {__VA_ARGS__};          \
    so__as = mem_grow_slice(so__a, so__as, so_countof(so__av)); \
    memcpy(so__as.data + so__as.len, so__av, sizeof(so__av));   \
    so__as.len += so_countof(so__av);                           \
    so__as;                                                     \
})

// slices_extend appends the elements of slice (or string) v to s and returns
// the extended slice, like Go's append(s, v...). If s lacks capacity, it is
// grown by a, which frees the old backing array, so s must be nil or
// allocated by a, and v must not point into the backing array of s.
// The returned slice is allocated; the caller owns it.
#define slices_extend(a, s, v) ({                                 \
    mem_allocator* so__a = (a);                                   \
    __auto_type so__es = (s);                                     \
    __auto_type so__ev = (v);                                     \
    so_extend(mem_grow_slice(so__a, so__es, so__ev.len), so__ev); \
})

// --- Searching and comparing ---

// slices_equal reports whether two slices are equal: the same length and all
// elements equal. Empty and nil slices are considered equal. The element
// types must be the same ordered type. Floating-point elements are compared
// with ==, so NaNs are not equal to anything and -0.0 equals 0.0.
#define slices_equal(s1, s2) ({                                            \
    __auto_type so__s1 = (s1);                                             \
    __auto_type so__s2 = (s2);                                             \
    _Static_assert(__builtin_types_compatible_p(__typeof__(*so__s1.data),  \
                                                __typeof__(*so__s2.data)), \
                   "slices_equal: different element types");               \
    slices__equal(so__s1.data, so__s1.len, so__s2.data, so__s2.len,        \
                  (so_int)sizeof(*so__s1.data),                            \
                  slices__eq_func_for(__typeof__(*so__s1.data)));          \
})

// slices_index returns the index of the first occurrence of v in a slice of
// an ordered type, or -1 if not present. v is converted to the element type.
// Floating-point elements are compared with ==, so a NaN is never found.
#define slices_index(s, v) ({                                                 \
    __auto_type so__s = (s);                                                  \
    __typeof__(*so__s.data) so__v = (v);                                      \
    slices__index(so__s.data, so__s.len, (so_int)sizeof(*so__s.data), &so__v, \
                  slices__eq_func_for(__typeof__(*so__s.data)));              \
})

// slices_contains reports whether v is present in a slice of an ordered type.
#define slices_contains(s, v) (slices_index(s, v) >= 0)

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

// slices__equal and slices__index compare elements with eq, which returns 0
// for equal elements.
bool slices__equal(const void* a, so_int alen, const void* b, so_int blen, so_int size,
                   cmp_func eq);
so_int slices__index(const void* data, so_int len, so_int size, const void* v, cmp_func eq);

// Go's == on floats differs from cmp_compare: NaN is not equal to itself.
// These return 0 when x == y, and 1 otherwise.
int slices__eq_float(const void* a, const void* b);
int slices__eq_double(const void* a, const void* b);

#define slices__eq_func_for(T)     \
    _Generic((T){0},               \
        float: slices__eq_float,   \
        double: slices__eq_double, \
        default: cmp_func_for(T))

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
