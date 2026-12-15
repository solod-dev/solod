#include "so/slices/slices.h"
#include "so/testing/testing.h"

// --- Bentley-McIlroy patterns ---

// The test vectors come from Go's slices (see gen/slices). For each input,
// they hold FNV hashes of the input and of Go's results. The test rebuilds
// the input with the same generator, sorts it, and compares the hashes.
// Matching the order of equal keys after an unstable sort shows that the
// port follows Go's algorithm step by step.

typedef struct {
    int n, m, dist, mode;
    uint64_t input, sorted, unstable, stable;
} sort_case;
static const sort_case sort_cases[] = {
#include "so/slices/testdata/sort.inc"
};

enum { max_n = 1025 };

// rng is the 64-bit LCG from gen/slices.
static uint64_t rng_next(uint64_t* s) {
    *s = *s * 6364136223846793005u + 1442695040888963407u;
    return *s >> 33;
}

static int rng_intn(uint64_t* s, int n) {
    return (int)(rng_next(s) % (uint64_t)n);
}

// fnv is FNV-1a over the values as 32-bit words.
typedef struct {
    uint64_t h;
} fnv;

static fnv fnv_new(void) {
    return (fnv){14695981039346656037u};
}

static void fnv_add(fnv* f, int v) {
    f->h ^= (uint32_t)v;
    f->h *= 1099511628211u;
}

so_define_slice(ints, int);

// pattern fills data[0:n] with the Bentley-McIlroy input for dist.
static void pattern(int* data, int n, int m, int dist) {
    uint64_t r = (uint64_t)n << 32 | (uint64_t)m << 8 | (uint64_t)dist;
    int j = 0, k = 1;
    for (int i = 0; i < n; i++) {
        switch (dist) {
            case 0:
                data[i] = i % m;
                break;  // sawtooth
            case 1:
                data[i] = rng_intn(&r, m);
                break;  // rand
            case 2:
                data[i] = (i * m + i) % n;
                break;  // stagger
            case 3:
                data[i] = i < m ? i : m;
                break;  // plateau
            case 4:     // shuffle
                if (rng_intn(&r, m) != 0) {
                    j += 2;
                    data[i] = j;
                } else {
                    k += 2;
                    data[i] = k;
                }
                break;
        }
    }
}

// modify fills out[0:n] with data changed by mode.
static void modify(int* out, const int* data, int n, int mode) {
    switch (mode) {
        case 0:  // copy
            for (int i = 0; i < n; i++) out[i] = data[i];
            break;
        case 1:  // reverse
            for (int i = 0; i < n; i++) out[i] = data[n - i - 1];
            break;
        case 2:  // reverse first half
            for (int i = 0; i < n / 2; i++) out[i] = data[n / 2 - i - 1];
            for (int i = n / 2; i < n; i++) out[i] = data[i];
            break;
        case 3:  // reverse second half
            for (int i = 0; i < n / 2; i++) out[i] = data[i];
            for (int i = n / 2; i < n; i++) out[i] = data[n - (i - n / 2) - 1];
            break;
        case 4:  // sorted
            for (int i = 0; i < n; i++) out[i] = data[i];
            slices_sort(((ints){out, n, n}));
            break;
        case 5:  // dither
            for (int i = 0; i < n; i++) out[i] = data[i] + i % 5;
            break;
    }
}

static uint64_t hash_ints(const int* vs, int n) {
    fnv f = fnv_new();
    for (int i = 0; i < n; i++) fnv_add(&f, vs[i]);
    return f.h;
}

// Elements of several sizes, to cover every path of the swap. Each one
// starts with the key, so one comparator serves all of them.
typedef struct {
    int key, id;
} pair8;
typedef struct {
    int key, id, pad;
} pair12;
typedef struct {
    int key, id;
    int64_t pad;
} pair16;
typedef struct {
    int key, id;
    char pad[92];
} pair100;

so_define_slice(pair8s, pair8);
so_define_slice(pair12s, pair12);
so_define_slice(pair16s, pair16);
so_define_slice(pair100s, pair100);

// compare_key compares elements by key, the first field.
static int compare_key(const void* a, const void* b) {
    return cmp_compare(*(const int*)a, *(const int*)b);
}

static pair8 buf8[max_n];
static pair12 buf12[max_n];
static pair16 buf16[max_n];
static pair100 buf100[max_n];

// check_pairs sorts (key, id) pairs of type T, made from keys, both ways,
// and compares the hashes of the resulting ids with the case.
#define check_pairs(t, c, keys, S, buf)                                       \
    do {                                                                      \
        S ps = {buf, (c)->n, (c)->n};                                         \
        for (int stable = 0; stable < 2; stable++) {                          \
            for (int j = 0; j < (c)->n; j++) {                                \
                ps.data[j].key = (keys)[j];                                   \
                ps.data[j].id = j;                                            \
            }                                                                 \
            if (stable) {                                                     \
                slices_sort_stable_func(ps, compare_key);                     \
            } else {                                                          \
                slices_sort_func(ps, compare_key);                            \
            }                                                                 \
            testing_want_true(t, slices_is_sorted_func(ps, compare_key));     \
            fnv f = fnv_new();                                                \
            for (int j = 0; j < (c)->n; j++) fnv_add(&f, ps.data[j].id);      \
            testing_want_equal(t, f.h, stable ? (c)->stable : (c)->unstable); \
        }                                                                     \
    } while (0)

static void test_bentley_mcilroy(testing_t* t) {
    static int data[max_n], keys[max_n], sorted[max_n];
    for (so_int i = 0; i < so_countof(sort_cases); i++) {
        testing_row(t, i);
        const sort_case* c = &sort_cases[i];
        pattern(data, c->n, c->m, c->dist);
        modify(keys, data, c->n, c->mode);
        if (!testing_want_equal(t, hash_ints(keys, c->n), c->input)) continue;

        for (int j = 0; j < c->n; j++) sorted[j] = keys[j];
        ints s = {sorted, c->n, c->n};
        slices_sort(s);
        testing_want_true(t, slices_is_sorted(s));
        testing_want_equal(t, hash_ints(sorted, c->n), c->sorted);

        check_pairs(t, c, keys, pair8s, buf8);
        check_pairs(t, c, keys, pair12s, buf12);
        check_pairs(t, c, keys, pair16s, buf16);
        check_pairs(t, c, keys, pair100s, buf100);
    }
}

// --- Floats ---

typedef struct {
    so_int n;
    const uint64_t* in;
    const uint64_t* out;
    uint64_t min, max;
} float_case;
static const float_case float_cases[] = {
#include "so/slices/testdata/float.inc"
};

so_define_slice(doubles, double);
so_define_slice(floats, float);

static uint64_t float_bits(double f) {
    uint64_t b;
    memcpy(&b, &f, sizeof(b));
    return b;
}

static double bits_float(uint64_t b) {
    double f;
    memcpy(&f, &b, sizeof(f));
    return f;
}

// same_float reports whether got is want, bit for bit, or both are NaNs.
// Go's min and max builtins may return a different NaN than the input.
static bool same_float(double got, uint64_t want) {
    double w = bits_float(want);
    if (w != w) return got != got;
    return float_bits(got) == want;
}

static void test_floats(testing_t* t) {
    static double buf[200];
    for (so_int i = 0; i < so_countof(float_cases); i++) {
        testing_row(t, i);
        const float_case* c = &float_cases[i];
        for (so_int j = 0; j < c->n; j++) buf[j] = bits_float(c->in[j]);
        doubles s = {buf, c->n, c->n};

        testing_want_true(t, same_float(slices_min(s), c->min));
        testing_want_true(t, same_float(slices_max(s), c->max));

        slices_sort(s);
        testing_want_true(t, slices_is_sorted(s));
        for (so_int j = 0; j < c->n; j++) {
            if (!testing_want_equal(t, float_bits(buf[j]), c->out[j])) break;
        }
    }
}

static void test_floats32(testing_t* t) {
    float nan = __builtin_nanf("");
    float vals[] = {1.0f, 999.9f, 3.14f, -400.4f, -5.14f};
    floats s = so_make_slice(floats, vals);
    testing_want_true(t, slices_min(s) == -400.4f);
    testing_want_true(t, slices_max(s) == 999.9f);

    // Any NaN propagates to the result.
    for (so_int i = 0; i < s.len; i++) {
        float saved = vals[i];
        vals[i] = nan;
        float lo = slices_min(s), hi = slices_max(s);
        testing_want_true(t, lo != lo);
        testing_want_true(t, hi != hi);
        vals[i] = saved;
    }

    // -0.0 is less than 0.0.
    float zeros[] = {0.0f, -0.0f, 0.0f};
    floats z = so_make_slice(floats, zeros);
    testing_want_true(t, __builtin_signbit(slices_min(z)));
    testing_want_true(t, !__builtin_signbit(slices_max(z)));

    // Sort puts NaNs first.
    float data[] = {2.0f, nan, -1.0f, nan, 0.5f};
    floats d = so_make_slice(floats, data);
    slices_sort(d);
    testing_want_true(t, data[0] != data[0] && data[1] != data[1]);
    testing_want_true(t, data[2] == -1.0f && data[3] == 0.5f && data[4] == 2.0f);
    testing_want_true(t, slices_is_sorted(d));
}

// --- Heapsort fallback ---

// This input makes pdqsort run out of bad pivot choices and fall back to
// heapsort (see gen/slices). The keys repeat, so the ids show whether the
// heapsort moved equal elements exactly as Go's does.
static const struct {
    int keys[64];
    int ids[64];
} heap_case = {
#include "so/slices/testdata/heap.inc"
};

static void test_heapsort(testing_t* t) {
    pair8 ps[64];
    for (int i = 0; i < 64; i++) ps[i] = (pair8){heap_case.keys[i], i};
    slices_sort_func(so_make_slice(pair8s, ps), compare_key);
    for (int i = 0; i < 64; i++) {
        testing_row(t, i);
        if (!testing_want_equal(t, ps[i].id, heap_case.ids[i])) break;
    }
}

// --- Adversary ---

// The adversary is based on the "antiquicksort" implementation by
// M. Douglas McIlroy (https://www.cs.dartmouth.edu/~doug/mdmspe.pdf),
// ported from Go's sort_test.go. It sets values during the sort to make a
// naive quicksort quadratic; pdqsort must stay at O(n*log(n)) comparisons.
// (It does so without the heapsort fallback; see test_heapsort for that.)
enum { adv_size = 10000 };

static struct {
    int data[adv_size];  // values, initialized to gas and set by the comparator
    so_int ncmp;         // number of comparisons
    int nsolid;          // number of elements set to non-gas values
    so_int candidate;    // guess at current pivot
    int gas;             // value for unset elements, higher than everything else
} adv;

static int adversary_compare(const void* a, const void* b) {
    adv.ncmp++;
    // The elements are not const: the comparator changes them on purpose.
    int* x = (int*)a;
    int* y = (int*)b;
    so_int i = x - adv.data;
    if (*x == adv.gas && *y == adv.gas) {
        if (i == adv.candidate) {
            *x = adv.nsolid++;  // freeze x
        } else {
            *y = adv.nsolid++;  // freeze y
        }
    }
    if (*x == adv.gas) {
        adv.candidate = i;
    } else if (*y == adv.gas) {
        adv.candidate = y - adv.data;
    }
    return cmp_compare(*x, *y);
}

static void test_adversary(testing_t* t) {
    adv.gas = adv_size - 1;
    for (int i = 0; i < adv_size; i++) adv.data[i] = adv.gas;
    adv.ncmp = 0;
    adv.nsolid = 0;
    adv.candidate = 0;

    ints s = so_make_slice(ints, adv.data);
    slices_sort_func(s, adversary_compare);

    // O(n*log(n)) comparisons; the factor 4 comes from Go's test.
    so_int lg = 0;
    while ((so_int)1 << lg < adv_size) lg++;
    testing_want_true(t, adv.ncmp <= adv_size * lg * 4);
    for (int i = 0; i < adv_size; i++) {
        if (!testing_want_equal(t, adv.data[i], i)) break;
    }
}

// --- Small cases ---

so_define_slice(i16s, int16_t);

static void test_sort_types(testing_t* t) {
    so_byte b[] = {3, 1, 255, 0, 2};
    so_bytes bs = so_make_slice(so_bytes, b);
    slices_sort(bs);
    testing_want_equal(t, so_bytes_string(bs), so_str("\x00\x01\x02\x03\xff"));

    int16_t h[] = {300, -300, 0, 32767, -32768};
    slices_sort(((i16s){h, 5, 5}));
    testing_want_equal(t, h[0], -32768);
    testing_want_equal(t, h[1], -300);
    testing_want_equal(t, h[4], 32767);

    so_string strs[] = {so_str("banana"), so_str(""), so_str("apple"), so_str("app"), so_str("b")};
    so_strings ss = so_make_slice(so_strings, strs);
    slices_sort(ss);
    testing_want_equal(t, strs[0], so_str(""));
    testing_want_equal(t, strs[1], so_str("app"));
    testing_want_equal(t, strs[2], so_str("apple"));
    testing_want_equal(t, strs[3], so_str("b"));
    testing_want_equal(t, strs[4], so_str("banana"));
    testing_want_true(t, slices_is_sorted(ss));
    testing_want_equal(t, slices_min(ss), so_str(""));
    testing_want_equal(t, slices_max(ss), so_str("banana"));
}

static void test_empty(testing_t* t) {
    ints nil = {0};
    slices_sort(nil);
    slices_sort_func(nil, compare_key);
    slices_sort_stable_func(nil, compare_key);
    testing_want_true(t, slices_is_sorted(nil));
    testing_want_true(t, slices_is_sorted_func(nil, compare_key));

    int one[] = {7};
    ints s = so_make_slice(ints, one);
    slices_sort(s);
    testing_want_true(t, slices_is_sorted(s));
    testing_want_equal(t, slices_min(s), 7);
    testing_want_equal(t, slices_max(s), 7);
}

static void test_is_sorted(testing_t* t) {
    int a[] = {1, 2, 2, 3};
    testing_want_true(t, slices_is_sorted(so_make_slice(ints, a)));
    int b[] = {1, 3, 2};
    testing_want_true(t, !slices_is_sorted(so_make_slice(ints, b)));
    int c[] = {2, 1};
    testing_want_true(t, !slices_is_sorted_func(so_make_slice(ints, c), compare_key));
}

static void test_min_max(testing_t* t) {
    // From Go's TestMinMax.
    static const struct {
        int data[3];
        so_int len;
        int min, max;
    } cases[] = {
        {{7}, 1, 7, 7},
        {{1, 2}, 2, 1, 2},
        {{2, 1}, 2, 1, 2},
        {{1, 2, 3}, 3, 1, 3},
        {{3, 2, 1}, 3, 1, 3},
        {{2, 1, 3}, 3, 1, 3},
        {{2, 2, 3}, 3, 2, 3},
        {{3, 2, 3}, 3, 2, 3},
        {{0, 2, -9}, 3, -9, 2},
    };
    for (so_int i = 0; i < so_countof(cases); i++) {
        testing_row(t, i);
        int data[3];
        memcpy(data, cases[i].data, sizeof(data));
        ints s = {data, cases[i].len, 3};
        testing_want_equal(t, slices_min(s), cases[i].min);
        testing_want_equal(t, slices_max(s), cases[i].max);
        testing_want_equal(t, slices_min_func(s, compare_key), cases[i].min);
        testing_want_equal(t, slices_max_func(s, compare_key), cases[i].max);
    }

    // With equal keys, the _func versions return the first one.
    pair8 ps[] = {{1, 0}, {2, 1}, {1, 2}, {2, 3}};
    pair8s p = so_make_slice(pair8s, ps);
    testing_want_equal(t, slices_min_func(p, compare_key).id, 0);
    testing_want_equal(t, slices_max_func(p, compare_key).id, 1);
}

static void test_min_max_panics(testing_t* t) {
    ints nil = {0};
    testing_want_panic(t, slices_min(nil));
    testing_want_panic(t, slices_max(nil));
    testing_want_panic(t, slices_min_func(nil, compare_key));
    testing_want_panic(t, slices_max_func(nil, compare_key));
}

static void test_eval_once(testing_t* t) {
    int a[] = {3, 1, 2};
    ints ss[] = {so_make_slice(ints, a), so_make_slice(ints, a)};
    ints* p = ss;
    slices_sort(*p++);
    testing_want_true(t, p == ss + 1);
    testing_want_equal(t, slices_min(*p++), 1);
    testing_want_true(t, p == ss + 2);
    p = ss;
    testing_want_true(t, slices_is_sorted(*p++));
    testing_want_true(t, p == ss + 1);
}

static const testing_test tests[] = {
    {"bentley_mcilroy", test_bentley_mcilroy},
    {"floats", test_floats},
    {"floats32", test_floats32},
    {"heapsort", test_heapsort},
    {"adversary", test_adversary},
    {"sort_types", test_sort_types},
    {"empty", test_empty},
    {"is_sorted", test_is_sorted},
    {"min_max", test_min_max},
    {"min_max_panics", test_min_max_panics},
    {"eval_once", test_eval_once},
};

const testing_suite slices_sort_tests = {"slices_sort", tests, so_countof(tests)};
