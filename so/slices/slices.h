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
#define slices_clone(a, s) ({                                                                                                        \
    mem_allocator* slices_clone__a = (a);                                                                                            \
    __auto_type slices_clone__cs = (s);                                                                                              \
    __typeof__(slices_clone__cs) slices_clone__c = {0};                                                                              \
    if (slices_clone__cs.data != NULL) {                                                                                             \
        slices_clone__c = mem_make_slice(slices_clone__a, __typeof__(slices_clone__cs), slices_clone__cs.len, slices_clone__cs.len); \
        if (slices_clone__cs.len > 0) {                                                                                              \
            memcpy(slices_clone__c.data, slices_clone__cs.data, (size_t)slices_clone__cs.len * sizeof(*slices_clone__c.data));       \
        }                                                                                                                            \
    }                                                                                                                                \
    slices_clone__c;                                                                                                                 \
})

// slices_append appends the values to s and returns the extended slice, like
// Go's append(s, values...). If s lacks capacity, it is grown by a, which
// frees the old backing array, so s must be nil or allocated by a. The values
// are copied before growing, so they may refer to elements of s.
// The returned slice is allocated; the caller owns it.
#define slices_append(a, s, ...) ({                                                                         \
    mem_allocator* slices_append__a = (a);                                                                  \
    __auto_type slices_append__as = (s);                                                                    \
    __typeof__(*slices_append__as.data) slices_append__av[] = {__VA_ARGS__};                                \
    slices_append__as = mem_grow_slice(slices_append__a, slices_append__as, so_countof(slices_append__av)); \
    memcpy(slices_append__as.data + slices_append__as.len, slices_append__av, sizeof(slices_append__av));   \
    slices_append__as.len += so_countof(slices_append__av);                                                 \
    slices_append__as;                                                                                      \
})

// slices_extend appends the elements of slice (or string) v to s and returns
// the extended slice, like Go's append(s, v...). If s lacks capacity, it is
// grown by a, which frees the old backing array, so s must be nil or
// allocated by a, and v must not point into the backing array of s.
// The returned slice is allocated; the caller owns it.
#define slices_extend(a, s, v) ({                                                                             \
    mem_allocator* slices_extend__a = (a);                                                                    \
    __auto_type slices_extend__es = (s);                                                                      \
    __auto_type slices_extend__ev = (v);                                                                      \
    so_extend(mem_grow_slice(slices_extend__a, slices_extend__es, slices_extend__ev.len), slices_extend__ev); \
})

// --- Searching and comparing ---

// slices_equal reports whether two slices are equal: the same length and all
// elements equal. Empty and nil slices are considered equal. The element
// types must be the same ordered type. Floating-point elements are compared
// with ==, so NaNs are not equal to anything and -0.0 equals 0.0.
#define slices_equal(s1, s2) ({                                                                             \
    __auto_type slices_equal__s1 = (s1);                                                                    \
    __auto_type slices_equal__s2 = (s2);                                                                    \
    _Static_assert(__builtin_types_compatible_p(__typeof__(*slices_equal__s1.data),                         \
                                                __typeof__(*slices_equal__s2.data)),                        \
                   "slices_equal: different element types");                                                \
    slices__equal(slices_equal__s1.data, slices_equal__s1.len, slices_equal__s2.data, slices_equal__s2.len, \
                  (so_int)sizeof(*slices_equal__s1.data),                                                   \
                  slices__eq_func_for(__typeof__(*slices_equal__s1.data)));                                 \
})

// slices_index returns the index of the first occurrence of v in a slice of
// an ordered type, or -1 if not present. v is converted to the element type.
// Floating-point elements are compared with ==, so a NaN is never found.
#define slices_index(s, v) ({                                                                                         \
    __auto_type slices_index__s = (s);                                                                                \
    __typeof__(*slices_index__s.data) slices_index__v = (v);                                                          \
    slices__index(slices_index__s.data, slices_index__s.len, (so_int)sizeof(*slices_index__s.data), &slices_index__v, \
                  slices__eq_func_for(__typeof__(*slices_index__s.data)));                                            \
})

// slices_contains reports whether v is present in a slice of an ordered type.
#define slices_contains(s, v) (slices_index(s, v) >= 0)

// --- Sorting ---

// slices_sort sorts a slice of an ordered type in ascending order.
// For floating-point numbers, NaNs are ordered before other values.
// The sort is not guaranteed to be stable.
#define slices_sort(s) ({                                                                       \
    __auto_type slices_sort__s = (s);                                                           \
    slices__sort(slices_sort__s.data, slices_sort__s.len, (so_int)sizeof(*slices_sort__s.data), \
                 cmp_func_for(__typeof__(*slices_sort__s.data)));                               \
})

// slices_sort_func sorts the slice s in ascending order as determined by the
// cmp function. The sort is not guaranteed to be stable.
//
// cmp must be a strict weak ordering: it returns a negative number when
// a < b, a positive number when a > b, and zero when a == b or a and b are
// incomparable. See https://en.wikipedia.org/wiki/Weak_ordering#Strict_weak_orderings.
#define slices_sort_func(s, cmp) ({                                                                                    \
    __auto_type slices_sort_func__s = (s);                                                                             \
    slices__sort(slices_sort_func__s.data, slices_sort_func__s.len, (so_int)sizeof(*slices_sort_func__s.data), (cmp)); \
})

// slices_sort_stable_func sorts the slice s while keeping the original order
// of equal elements, using cmp to compare elements like slices_sort_func.
#define slices_sort_stable_func(s, cmp) ({                                                                                                         \
    __auto_type slices_sort_stable_func__s = (s);                                                                                                  \
    slices__sort_stable(slices_sort_stable_func__s.data, slices_sort_stable_func__s.len, (so_int)sizeof(*slices_sort_stable_func__s.data), (cmp)); \
})

// slices_is_sorted reports whether a slice of an ordered type is sorted in
// ascending order.
#define slices_is_sorted(s) ({                                                                                      \
    __auto_type slices_is_sorted__s = (s);                                                                          \
    slices__is_sorted(slices_is_sorted__s.data, slices_is_sorted__s.len, (so_int)sizeof(*slices_is_sorted__s.data), \
                      cmp_func_for(__typeof__(*slices_is_sorted__s.data)));                                         \
})

// slices_is_sorted_func reports whether the slice s is sorted in ascending
// order, with cmp as the comparison function as defined by slices_sort_func.
#define slices_is_sorted_func(s, cmp) ({                                                                                                   \
    __auto_type slices_is_sorted_func__s = (s);                                                                                            \
    slices__is_sorted(slices_is_sorted_func__s.data, slices_is_sorted_func__s.len, (so_int)sizeof(*slices_is_sorted_func__s.data), (cmp)); \
})

// --- Minimum and maximum ---

// slices_min returns the minimal value in a slice of an ordered type.
// It panics if the slice is empty. For floating-point numbers, slices_min
// propagates NaNs (any NaN value in s forces the result to be NaN), and
// -0.0 is less than 0.0.
#define slices_min(s) ({                                                                                             \
    __auto_type slices_min__s = (s);                                                                                 \
    slices_min__s.data[slices__min_index(slices_min__s.data, slices_min__s.len, (so_int)sizeof(*slices_min__s.data), \
                                         slices__min_func_for(__typeof__(*slices_min__s.data)))];                    \
})

// slices_min_func returns the minimal value in s, using cmp to compare
// elements. It panics if s is empty. If there is more than one minimal
// element according to cmp, slices_min_func returns the first one.
#define slices_min_func(s, cmp) ({                                                                                                                \
    __auto_type slices_min_func__s = (s);                                                                                                         \
    slices_min_func__s.data[slices__min_index(slices_min_func__s.data, slices_min_func__s.len, (so_int)sizeof(*slices_min_func__s.data), (cmp))]; \
})

// slices_max returns the maximal value in a slice of an ordered type.
// It panics if the slice is empty. For floating-point numbers, slices_max
// propagates NaNs (any NaN value in s forces the result to be NaN), and
// 0.0 is greater than -0.0.
#define slices_max(s) ({                                                                                             \
    __auto_type slices_max__s = (s);                                                                                 \
    slices_max__s.data[slices__max_index(slices_max__s.data, slices_max__s.len, (so_int)sizeof(*slices_max__s.data), \
                                         slices__max_func_for(__typeof__(*slices_max__s.data)))];                    \
})

// slices_max_func returns the maximal value in s, using cmp to compare
// elements. It panics if s is empty. If there is more than one maximal
// element according to cmp, slices_max_func returns the first one.
#define slices_max_func(s, cmp) ({                                                                                                                \
    __auto_type slices_max_func__s = (s);                                                                                                         \
    slices_max_func__s.data[slices__max_index(slices_max_func__s.data, slices_max_func__s.len, (so_int)sizeof(*slices_max_func__s.data), (cmp))]; \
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
