// Copyright 2022 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Sorting, ported from Go's slices/sort.go and slices/zsortanyfunc.go.
// The algorithms follow Go step by step, so the results (including the order
// of equal elements in an unstable sort) match Go's.

#include "so/bits/bits.h"
#include "so/slices/slices.h"

// sorter is a slice of elements of any size with a comparison function.
typedef struct {
    so_byte* data;
    so_int size;
    cmp_func cmp;
} sorter;

static inline so_byte* at(const sorter* s, so_int i) {
    return s->data + i * s->size;
}

// less reports whether data[i] < data[j].
static inline bool less(const sorter* s, so_int i, so_int j) {
    return s->cmp(at(s, i), at(s, j)) < 0;
}

// swap_small swaps n <= 16 bytes. Called with a constant n, it compiles to
// a few loads and stores.
static inline void swap_small(so_byte* a, so_byte* b, size_t n) {
    so_byte tmp[16];
    memcpy(tmp, a, n);
    memcpy(a, b, n);
    memcpy(b, tmp, n);
}

static void swap_large(so_byte* a, so_byte* b, so_int n) {
    so_byte tmp[64];
    while (n > 0) {
        so_int k = n < (so_int)sizeof(tmp) ? n : (so_int)sizeof(tmp);
        memcpy(tmp, a, (size_t)k);
        memcpy(a, b, (size_t)k);
        memcpy(b, tmp, (size_t)k);
        a += k;
        b += k;
        n -= k;
    }
}

// swap swaps data[i] and data[j].
static inline void swap(const sorter* s, so_int i, so_int j) {
    if (i == j) return;  // memcpy rejects overlapping buffers
    so_byte* a = at(s, i);
    so_byte* b = at(s, j);
    switch (s->size) {
        case 1:
            swap_small(a, b, 1);
            break;
        case 2:
            swap_small(a, b, 2);
            break;
        case 4:
            swap_small(a, b, 4);
            break;
        case 8:
            swap_small(a, b, 8);
            break;
        case 16:
            swap_small(a, b, 16);
            break;
        default:
            swap_large(a, b, s->size);
            break;
    }
}

// mid returns (i + j) / 2 without overflow.
static inline so_int mid(so_int i, so_int j) {
    return (so_int)(((so_uint)i + (so_uint)j) >> 1);
}

// --- Unstable sort (pdqsort) ---

typedef enum {
    unknown_hint,
    increasing_hint,
    decreasing_hint,
} sorted_hint;

// xorshift paper: https://www.jstatsoft.org/article/view/v008i14/xorshift.pdf
static uint64_t xorshift_next(uint64_t* r) {
    *r ^= *r << 13;
    *r ^= *r >> 7;
    *r ^= *r << 17;
    return *r;
}

static so_uint next_power_of_two(so_int length) {
    return (so_uint)1 << bits_len((so_uint)length);
}

// insertion_sort sorts data[a:b] using insertion sort.
static void insertion_sort(const sorter* s, so_int a, so_int b) {
    for (so_int i = a + 1; i < b; i++) {
        for (so_int j = i; j > a && less(s, j, j - 1); j--) {
            swap(s, j, j - 1);
        }
    }
}

// sift_down implements the heap property on data[lo:hi].
// first is an offset into the array where the root of the heap lies.
static void sift_down(const sorter* s, so_int lo, so_int hi, so_int first) {
    so_int root = lo;
    for (;;) {
        so_int child = 2 * root + 1;
        if (child >= hi) break;
        if (child + 1 < hi && less(s, first + child, first + child + 1)) {
            child++;
        }
        if (!less(s, first + root, first + child)) return;
        swap(s, first + root, first + child);
        root = child;
    }
}

static void heap_sort(const sorter* s, so_int a, so_int b) {
    so_int first = a;
    so_int lo = 0;
    so_int hi = b - a;

    // Build heap with greatest element at top.
    for (so_int i = (hi - 1) / 2; i >= 0; i--) {
        sift_down(s, i, hi, first);
    }

    // Pop elements, largest first, into end of data.
    for (so_int i = hi - 1; i >= 0; i--) {
        swap(s, first, first + i);
        sift_down(s, lo, i, first);
    }
}

// partition does one quicksort partition.
// Let p = data[pivot]
// Moves elements in data[a:b] around, so that data[i]<p and data[j]>=p for
// i<newpivot and j>newpivot. On return, data[newpivot] = p. Sets
// *already_partitioned if no elements were moved.
static so_int partition(const sorter* s, so_int a, so_int b, so_int pivot, bool* already_partitioned) {
    swap(s, a, pivot);
    so_int i = a + 1, j = b - 1;  // inclusive of the elements remaining to be partitioned

    while (i <= j && less(s, i, a)) i++;
    while (i <= j && !less(s, j, a)) j--;
    if (i > j) {
        swap(s, j, a);
        *already_partitioned = true;
        return j;
    }
    swap(s, i, j);
    i++;
    j--;

    for (;;) {
        while (i <= j && less(s, i, a)) i++;
        while (i <= j && !less(s, j, a)) j--;
        if (i > j) break;
        swap(s, i, j);
        i++;
        j--;
    }
    swap(s, j, a);
    *already_partitioned = false;
    return j;
}

// partition_equal partitions data[a:b] into elements equal to data[pivot]
// followed by elements greater than data[pivot]. It assumes that data[a:b]
// does not contain elements smaller than the data[pivot].
static so_int partition_equal(const sorter* s, so_int a, so_int b, so_int pivot) {
    swap(s, a, pivot);
    so_int i = a + 1, j = b - 1;  // inclusive of the elements remaining to be partitioned

    for (;;) {
        while (i <= j && !less(s, a, i)) i++;
        while (i <= j && less(s, a, j)) j--;
        if (i > j) break;
        swap(s, i, j);
        i++;
        j--;
    }
    return i;
}

// partial_insertion_sort partially sorts a slice, returns true if the slice
// is sorted at the end.
static bool partial_insertion_sort(const sorter* s, so_int a, so_int b) {
    enum {
        max_steps = 5,          // maximum number of adjacent out-of-order pairs that will get shifted
        shortest_shifting = 50  // don't shift any elements on short arrays
    };
    so_int i = a + 1;
    for (int step = 0; step < max_steps; step++) {
        while (i < b && !less(s, i, i - 1)) i++;

        if (i == b) return true;

        if (b - a < shortest_shifting) return false;

        swap(s, i, i - 1);

        // Shift the smaller one to the left.
        // (Go goes down to index 1, not a + 1; kept as is.)
        if (i - a >= 2) {
            for (so_int j = i - 1; j >= 1; j--) {
                if (!less(s, j, j - 1)) break;
                swap(s, j, j - 1);
            }
        }
        // Shift the greater one to the right.
        if (b - i >= 2) {
            for (so_int j = i + 1; j < b; j++) {
                if (!less(s, j, j - 1)) break;
                swap(s, j, j - 1);
            }
        }
    }
    return false;
}

// break_patterns scatters some elements around in an attempt to break some
// patterns that might cause imbalanced partitions in quicksort.
static void break_patterns(const sorter* s, so_int a, so_int b) {
    so_int length = b - a;
    if (length >= 8) {
        uint64_t random = (uint64_t)length;
        so_uint modulus = next_power_of_two(length);

        for (so_int idx = a + (length / 4) * 2 - 1; idx <= a + (length / 4) * 2 + 1; idx++) {
            so_int other = (so_int)((so_uint)xorshift_next(&random) & (modulus - 1));
            if (other >= length) other -= length;
            swap(s, idx, a + other);
        }
    }
}

// order2 orders indices *a and *b so that data[*a] <= data[*b].
static void order2(const sorter* s, so_int* a, so_int* b, int* swaps) {
    if (less(s, *b, *a)) {
        (*swaps)++;
        so_int t = *a;
        *a = *b;
        *b = t;
    }
}

// median returns x where data[x] is the median of data[a],data[b],data[c],
// where x is a, b, or c.
static so_int median(const sorter* s, so_int a, so_int b, so_int c, int* swaps) {
    order2(s, &a, &b, swaps);
    order2(s, &b, &c, swaps);
    order2(s, &a, &b, swaps);
    return b;
}

// median_adjacent finds the median of data[a - 1], data[a], data[a + 1].
static so_int median_adjacent(const sorter* s, so_int a, int* swaps) {
    return median(s, a - 1, a, a + 1, swaps);
}

// choose_pivot chooses a pivot in data[a:b].
//
// [0,8): chooses a static pivot.
// [8,shortest_ninther): uses the simple median-of-three method.
// [shortest_ninther,∞): uses the Tukey ninther method.
static so_int choose_pivot(const sorter* s, so_int a, so_int b, sorted_hint* hint) {
    enum {
        shortest_ninther = 50,
        max_swaps = 4 * 3
    };

    so_int l = b - a;
    int swaps = 0;
    so_int i = a + l / 4 * 1;
    so_int j = a + l / 4 * 2;
    so_int k = a + l / 4 * 3;

    if (l >= 8) {
        if (l >= shortest_ninther) {
            // Tukey ninther method, the idea came from Rust's implementation.
            i = median_adjacent(s, i, &swaps);
            j = median_adjacent(s, j, &swaps);
            k = median_adjacent(s, k, &swaps);
        }
        // Find the median among i, j, k and stores it into j.
        j = median(s, i, j, k, &swaps);
    }

    switch (swaps) {
        case 0:
            *hint = increasing_hint;
            break;
        case max_swaps:
            *hint = decreasing_hint;
            break;
        default:
            *hint = unknown_hint;
            break;
    }
    return j;
}

static void reverse_range(const sorter* s, so_int a, so_int b) {
    so_int i = a;
    so_int j = b - 1;
    while (i < j) {
        swap(s, i, j);
        i++;
        j--;
    }
}

// pdqsort sorts data[a:b].
// The algorithm based on pattern-defeating quicksort(pdqsort), but without
// the optimizations from BlockQuicksort.
// pdqsort paper: https://arxiv.org/pdf/2106.05123.pdf
// C++ implementation: https://github.com/orlp/pdqsort
// Rust implementation: https://docs.rs/pdqsort/latest/pdqsort/
// limit is the number of allowed bad (very unbalanced) pivots before falling
// back to heapsort.
static void pdqsort(const sorter* s, so_int a, so_int b, so_int limit) {
    enum { max_insertion = 12 };

    bool was_balanced = true;     // whether the last partitioning was reasonably balanced
    bool was_partitioned = true;  // whether the slice was already partitioned

    for (;;) {
        so_int length = b - a;

        if (length <= max_insertion) {
            insertion_sort(s, a, b);
            return;
        }

        // Fall back to heapsort if too many bad choices were made.
        if (limit == 0) {
            heap_sort(s, a, b);
            return;
        }

        // If the last partitioning was imbalanced, we need to breaking patterns.
        if (!was_balanced) {
            break_patterns(s, a, b);
            limit--;
        }

        sorted_hint hint;
        so_int pivot = choose_pivot(s, a, b, &hint);
        if (hint == decreasing_hint) {
            reverse_range(s, a, b);
            // The chosen pivot was pivot-a elements after the start of the array.
            // After reversing it is pivot-a elements before the end of the array.
            // The idea came from Rust's implementation.
            pivot = (b - 1) - (pivot - a);
            hint = increasing_hint;
        }

        // The slice is likely already sorted.
        if (was_balanced && was_partitioned && hint == increasing_hint) {
            if (partial_insertion_sort(s, a, b)) return;
        }

        // Probably the slice contains many duplicate elements, partition the
        // slice into elements equal to and elements greater than the pivot.
        if (a > 0 && !less(s, a - 1, pivot)) {
            a = partition_equal(s, a, b, pivot);
            continue;
        }

        bool already_partitioned;
        so_int m = partition(s, a, b, pivot, &already_partitioned);
        was_partitioned = already_partitioned;

        so_int left_len = m - a, right_len = b - m;
        so_int balance_threshold = length / 8;
        if (left_len < right_len) {
            was_balanced = left_len >= balance_threshold;
            pdqsort(s, a, m, limit);
            a = m + 1;
        } else {
            was_balanced = right_len >= balance_threshold;
            pdqsort(s, m + 1, b, limit);
            b = m;
        }
    }
}

void slices__sort(void* data, so_int len, so_int size, cmp_func cmp) {
    sorter s = {data, size, cmp};
    pdqsort(&s, 0, len, bits_len((so_uint)len));
}

// --- Stable sort (insertion sort + SymMerge) ---

static void swap_range(const sorter* s, so_int a, so_int b, so_int n) {
    for (so_int i = 0; i < n; i++) {
        swap(s, a + i, b + i);
    }
}

// rotate rotates two consecutive blocks u = data[a:m] and v = data[m:b] in data:
// Data of the form 'x u v y' is changed to 'x v u y'.
// rotate performs at most b-a many calls to swap,
// and it assumes non-degenerate arguments: a < m && m < b.
static void rotate(const sorter* s, so_int a, so_int m, so_int b) {
    so_int i = m - a;
    so_int j = b - m;

    while (i != j) {
        if (i > j) {
            swap_range(s, m - i, m, j);
            i -= j;
        } else {
            swap_range(s, m - i, m + j - i, i);
            j -= i;
        }
    }
    // i == j
    swap_range(s, m - i, m, i);
}

// sym_merge merges the two sorted subsequences data[a:m] and data[m:b] using
// the SymMerge algorithm from Pok-Son Kim and Arne Kutzner, "Stable Minimum
// Storage Merging by Symmetric Comparisons", in Susanne Albers and Tomasz
// Radzik, editors, Algorithms - ESA 2004, volume 3221 of Lecture Notes in
// Computer Science, pages 714-723. Springer, 2004.
//
// Let M = m-a and N = b-n. Wolog M < N.
// The recursion depth is bound by ceil(log(N+M)).
// The algorithm needs O(M*log(N/M + 1)) calls to less.
// The algorithm needs O((M+N)*log(M)) calls to swap.
//
// sym_merge assumes non-degenerate arguments: a < m && m < b.
// Having the caller check this condition eliminates many leaf recursion
// calls, which improves performance.
static void sym_merge(const sorter* s, so_int a, so_int m, so_int b) {
    // Avoid unnecessary recursions of sym_merge
    // by direct insertion of data[a] into data[m:b]
    // if data[a:m] only contains one element.
    if (m - a == 1) {
        // Use binary search to find the lowest index i
        // such that data[i] >= data[a] for m <= i < b.
        // Exit the search loop with i == b in case no such index exists.
        so_int i = m;
        so_int j = b;
        while (i < j) {
            so_int h = mid(i, j);
            if (less(s, h, a)) {
                i = h + 1;
            } else {
                j = h;
            }
        }
        // Swap values until data[a] reaches the position before i.
        for (so_int k = a; k < i - 1; k++) {
            swap(s, k, k + 1);
        }
        return;
    }

    // Avoid unnecessary recursions of sym_merge
    // by direct insertion of data[m] into data[a:m]
    // if data[m:b] only contains one element.
    if (b - m == 1) {
        // Use binary search to find the lowest index i
        // such that data[i] > data[m] for a <= i < m.
        // Exit the search loop with i == m in case no such index exists.
        so_int i = a;
        so_int j = m;
        while (i < j) {
            so_int h = mid(i, j);
            if (!less(s, m, h)) {
                i = h + 1;
            } else {
                j = h;
            }
        }
        // Swap values until data[m] reaches the position i.
        for (so_int k = m; k > i; k--) {
            swap(s, k, k - 1);
        }
        return;
    }

    so_int md = mid(a, b);
    so_int n = md + m;
    so_int start, r;
    if (m > md) {
        start = n - b;
        r = md;
    } else {
        start = a;
        r = m;
    }
    so_int p = n - 1;

    while (start < r) {
        so_int c = mid(start, r);
        if (!less(s, p - c, c)) {
            start = c + 1;
        } else {
            r = c;
        }
    }

    so_int end = n - start;
    if (start < m && m < end) rotate(s, start, m, end);
    if (a < start && start < md) sym_merge(s, a, start, md);
    if (md < end && end < b) sym_merge(s, md, end, b);
}

void slices__sort_stable(void* data, so_int len, so_int size, cmp_func cmp) {
    sorter st = {data, size, cmp};
    const sorter* s = &st;
    so_int n = len;

    so_int block_size = 20;  // must be > 0
    so_int a = 0, b = block_size;
    while (b <= n) {
        insertion_sort(s, a, b);
        a = b;
        b += block_size;
    }
    insertion_sort(s, a, n);

    while (block_size < n) {
        a = 0;
        b = 2 * block_size;
        while (b <= n) {
            sym_merge(s, a, a + block_size, b);
            a = b;
            b += 2 * block_size;
        }
        so_int m = a + block_size;
        if (m < n) sym_merge(s, a, m, n);
        block_size *= 2;
    }
}

// --- Queries ---

bool slices__is_sorted(const void* data, so_int len, so_int size, cmp_func cmp) {
    const so_byte* p = data;
    for (so_int i = len - 1; i > 0; i--) {
        if (cmp(p + i * size, p + (i - 1) * size) < 0) return false;
    }
    return true;
}

so_int slices__min_index(const void* data, so_int len, so_int size, cmp_func cmp) {
    if (len < 1) so_panic("slices_min: empty list");
    const so_byte* p = data;
    so_int m = 0;
    for (so_int i = 1; i < len; i++) {
        if (cmp(p + i * size, p + m * size) < 0) m = i;
    }
    return m;
}

so_int slices__max_index(const void* data, so_int len, so_int size, cmp_func cmp) {
    if (len < 1) so_panic("slices_max: empty list");
    const so_byte* p = data;
    so_int m = 0;
    for (so_int i = 1; i < len; i++) {
        if (cmp(p + i * size, p + m * size) > 0) m = i;
    }
    return m;
}

// min_order is the order of Go's min builtin: a NaN is less than any number,
// and -0.0 is less than 0.0. With it, the first NaN becomes the minimum and
// stays. A float converts to double exactly, so one function serves both.
static int min_order(double x, double y) {
    bool xnan = x != x, ynan = y != y;
    if (xnan || ynan) return ynan - xnan;
    // Equal values differ only if they are zeros of different signs.
    if (x == y) return (bool)__builtin_signbit(y) - (bool)__builtin_signbit(x);
    return (x > y) - (x < y);
}

// max_order is the order of Go's max builtin: a NaN is greater than any
// number, and 0.0 is greater than -0.0.
static int max_order(double x, double y) {
    bool xnan = x != x, ynan = y != y;
    if (xnan || ynan) return xnan - ynan;
    if (x == y) return (bool)__builtin_signbit(y) - (bool)__builtin_signbit(x);
    return (x > y) - (x < y);
}

int slices__min_float(const void* a, const void* b) {
    return min_order(*(const float*)a, *(const float*)b);
}

int slices__min_double(const void* a, const void* b) {
    return min_order(*(const double*)a, *(const double*)b);
}

int slices__max_float(const void* a, const void* b) {
    return max_order(*(const float*)a, *(const float*)b);
}

int slices__max_double(const void* a, const void* b) {
    return max_order(*(const double*)a, *(const double*)b);
}
