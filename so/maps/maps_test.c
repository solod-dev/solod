#include "so/maps/maps.h"
#include "so/testing/testing.h"

maps_define(int_map, so_int, so_int);
maps_define(str_int_map, so_string, so_int);
maps_define(bool_map, bool, int);
maps_define(char_map, char, int);
maps_define(schar_map, signed char, int);
maps_define(uchar_map, unsigned char, int);
maps_define(short_map, short, int);
maps_define(ushort_map, unsigned short, int);
maps_define(cint_map, int, int);
maps_define(uint_map, unsigned int, int);
maps_define(long_map, long, int);
maps_define(ulong_map, unsigned long, int);
maps_define(llong_map, long long, int);
maps_define(ullong_map, unsigned long long, int);
maps_define(float_map, float, int);
maps_define(double_map, double, int);
maps_define(ptr_map, void*, int);
maps_define(cptr_map, const void*, int);

static void test_basic_int(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    int_map m = maps_new(int_map, a, 0);
    testing_want_equal(t, maps_len(&m), 0);
    testing_want_equal(t, maps_has(&m, 1), false);
    testing_want_equal(t, maps_get(&m, 1), 0);

    bool ok = true;
    testing_want_equal(t, maps_lookup(&m, 1, &ok), 0);
    testing_want_equal(t, ok, false);

    maps_set(&m, 1, 10);
    maps_set(&m, 2, 0);  // explicit zero value
    maps_set(&m, -5, 50);
    testing_want_equal(t, maps_len(&m), 3);

    testing_want_equal(t, maps_has(&m, 1), true);
    testing_want_equal(t, maps_get(&m, 1), 10);
    testing_want_equal(t, maps_lookup(&m, 2, &ok), 0);
    testing_want_equal(t, ok, true);
    testing_want_equal(t, maps_lookup(&m, 99, &ok), 0);
    testing_want_equal(t, ok, false);
    testing_want_equal(t, maps_lookup(&m, -5, NULL), 50);

    // Overwrite existing key.
    maps_set(&m, 1, 100);
    testing_want_equal(t, maps_len(&m), 3);
    testing_want_equal(t, maps_get(&m, 1), 100);

    // Delete existing and missing keys.
    maps_delete(&m, 99);
    testing_want_equal(t, maps_len(&m), 3);
    maps_delete(&m, 2);
    testing_want_equal(t, maps_len(&m), 2);
    testing_want_equal(t, maps_has(&m, 2), false);
    testing_want_equal(t, maps_get(&m, 1), 100);
    testing_want_equal(t, maps_get(&m, -5), 50);

    // Re-insert deleted key.
    maps_set(&m, 2, 20);
    testing_want_equal(t, maps_len(&m), 3);
    testing_want_equal(t, maps_get(&m, 2), 20);

    maps_free(&m);
}

static void test_basic_string(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    str_int_map m = maps_new(str_int_map, a, 0);

    maps_set(&m, so_str(""), 1);
    maps_set(&m, so_str("a"), 2);
    maps_set(&m, so_str("ab"), 3);
    maps_set(&m, so_str("abc"), 4);
    maps_set(&m, so_str("abcd"), 5);
    maps_set(&m, so_str("a\0b"), 6);
    maps_set(&m, so_str("a\0c"), 7);
    maps_set(&m, so_str("a_longer_key_that_exceeds_sixteen_bytes_easily"), 8);
    testing_want_equal(t, maps_len(&m), 8);

    // Zero string equals empty string.
    bool ok = false;
    testing_want_equal(t, maps_lookup(&m, (so_string){0}, &ok), 1);
    testing_want_equal(t, ok, true);

    // Lookup using a distinct backing buffer (value equality, not pointer equality).
    so_byte buf[] = "a_longer_key_that_exceeds_sixteen_bytes_easily";
    so_string copy = {buf, (so_int)sizeof(buf) - 1};
    testing_want_equal(t, maps_get(&m, copy), 8);

    // Embedded NUL bytes stay distinct.
    testing_want_equal(t, maps_get(&m, so_str("a\0b")), 6);
    testing_want_equal(t, maps_get(&m, so_str("a\0c")), 7);
    testing_want_equal(t, maps_has(&m, so_str("a\0d")), false);

    maps_delete(&m, so_str(""));
    testing_want_equal(t, maps_has(&m, (so_string){0}), false);
    testing_want_equal(t, maps_len(&m), 7);

    maps_free(&m);
}

static void test_zero_map(testing_t* t) {
    int_map m = {0};
    testing_want_equal(t, maps_len(&m), 0);
    testing_want_equal(t, maps_has(&m, 1), false);
    testing_want_equal(t, maps_get(&m, 1), 0);

    bool ok = true;
    testing_want_equal(t, maps_lookup(&m, 1, &ok), 0);
    testing_want_equal(t, ok, false);

    maps_delete(&m, 1);
    maps_clear(&m);
    maps_free(&m);

    maps_iter it = maps_range(&m);
    testing_want_equal(t, maps_iter_next(&it), false);

    testing_want_panic(t, maps_set(&m, 1, 2));
}

static void test_alloc_behavior(testing_t* t) {
    mem_allocator* base = testing_allocator(t);

    // cap == 0 allocates lazily on first maps_set.
    mem_tracker tr = mem_new_tracker(base);
    mem_allocator a = mem_tracker_as_allocator(&tr);
    int_map m = maps_new(int_map, &a, 0);
    testing_want_equal(t, mem_tracker_stats(&tr).mallocs, 0);
    testing_want_equal(t, maps_has(&m, 1), false);
    testing_want_equal(t, mem_tracker_stats(&tr).mallocs, 0);
    maps_set(&m, 1, 10);
    testing_want_equal(t, mem_tracker_stats(&tr).mallocs, 1);
    maps_free(&m);
    testing_want_equal(t, mem_tracker_stats(&tr).alloc, 0);

    // cap > 0 pre-allocates enough capacity for cap entries (plus overwrites) without resizing.
    tr = mem_new_tracker(base);
    a = mem_tracker_as_allocator(&tr);
    m = maps_new(int_map, &a, 12);
    testing_want_equal(t, mem_tracker_stats(&tr).mallocs, 1);
    for (so_int i = 0; i < 12; i++) {
        maps_set(&m, i, i * 10);
    }
    testing_want_equal(t, mem_tracker_stats(&tr).mallocs, 1);
    // Overwriting existing keys at full load should not resize.
    for (so_int i = 0; i < 12; i++) {
        maps_set(&m, i, i * 20);
    }
    testing_want_equal(t, mem_tracker_stats(&tr).mallocs, 1);
    // 13th distinct key triggers one resize.
    maps_set(&m, 12, 120);
    testing_want_equal(t, mem_tracker_stats(&tr).mallocs, 2);
    maps_free(&m);
    testing_want_equal(t, mem_tracker_stats(&tr).alloc, 0);

    // Larger capacity hint.
    tr = mem_new_tracker(base);
    a = mem_tracker_as_allocator(&tr);
    m = maps_new(int_map, &a, 100);
    testing_want_equal(t, mem_tracker_stats(&tr).mallocs, 1);
    for (so_int i = 0; i < 100; i++) {
        maps_set(&m, i, i);
    }
    testing_want_equal(t, mem_tracker_stats(&tr).mallocs, 1);
    maps_free(&m);
    testing_want_equal(t, mem_tracker_stats(&tr).alloc, 0);
}

static void test_clear_and_free(testing_t* t) {
    mem_allocator* base = testing_allocator(t);
    mem_tracker tr = mem_new_tracker(base);
    mem_allocator a = mem_tracker_as_allocator(&tr);

    int_map m = maps_new(int_map, &a, 0);
    maps_clear(&m);  // clear before any allocation
    for (so_int i = 0; i < 50; i++) {
        maps_set(&m, i, i + 1);
    }
    uint64_t allocs_before = mem_tracker_stats(&tr).mallocs;
    maps_clear(&m);
    testing_want_equal(t, maps_len(&m), 0);
    for (so_int i = 0; i < 50; i++) {
        testing_want_equal(t, maps_has(&m, i), false);
    }
    maps_iter it = maps_range(&m);
    testing_want_equal(t, maps_iter_next(&it), false);

    // Reuse kept capacity without new allocations.
    for (so_int i = 0; i < 50; i++) {
        maps_set(&m, i + 100, i);
    }
    testing_want_equal(t, mem_tracker_stats(&tr).mallocs, allocs_before);
    testing_want_equal(t, maps_len(&m), 50);
    testing_want_equal(t, maps_get(&m, 149), 49);

    // Double free is safe.
    maps_free(&m);
    maps_free(&m);
    testing_want_equal(t, mem_tracker_stats(&tr).alloc, 0);

    // Reuse after free re-allocates lazily.
    maps_set(&m, 7, 77);
    testing_want_equal(t, maps_len(&m), 1);
    testing_want_equal(t, maps_get(&m, 7), 77);
    maps_free(&m);
    testing_want_equal(t, mem_tracker_stats(&tr).alloc, 0);
}

static void test_growth_and_delete(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    int_map m = maps_new(int_map, a, 0);

    const so_int n = 2000;
    for (so_int i = 0; i < n; i++) {
        maps_set(&m, i, i * 3 + 1);
    }
    testing_want_equal(t, maps_len(&m), n);
    for (so_int i = 0; i < n; i++) {
        bool ok = false;
        so_int v = maps_lookup(&m, i, &ok);
        if (!ok || v != i * 3 + 1) {
            testing_fail(t, "lookup mismatch after growth");
            break;
        }
    }

    // Delete odd keys.
    for (so_int i = 1; i < n; i += 2) {
        maps_delete(&m, i);
    }
    testing_want_equal(t, maps_len(&m), n / 2);
    for (so_int i = 0; i < n; i++) {
        bool ok = false;
        so_int v = maps_lookup(&m, i, &ok);
        if (i % 2 == 1) {
            if (ok) {
                testing_fail(t, "deleted odd key still present");
                break;
            }
        } else {
            if (!ok || v != i * 3 + 1) {
                testing_fail(t, "even key missing or corrupted after delete");
                break;
            }
        }
    }

    // Delete remaining even keys.
    for (so_int i = 0; i < n; i += 2) {
        maps_delete(&m, i);
    }
    testing_want_equal(t, maps_len(&m), 0);

    // Re-insert into emptied table.
    for (so_int i = 0; i < 500; i++) {
        maps_set(&m, -i - 1, i);
    }
    testing_want_equal(t, maps_len(&m), 500);
    for (so_int i = 0; i < 500; i++) {
        if (maps_get(&m, -i - 1) != i) {
            testing_fail(t, "re-inserted key mismatch");
            break;
        }
    }

    maps_free(&m);
}

static uint64_t const_hash(const void* key, uint64_t seed) {
    (void)key;
    (void)seed;
    return UINT64_C(0x123456789abcdef0);
}

static bool eq_so_int(const void* a, const void* b) {
    return *(const so_int*)a == *(const so_int*)b;
}

static void test_hash_collisions(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    int_map m = maps_new_func(int_map, a, 0, const_hash, eq_so_int);

    const so_int n = 100;
    for (so_int i = 0; i < n; i++) {
        maps_set(&m, i, i * 10);
    }
    testing_want_equal(t, maps_len(&m), n);
    for (so_int i = 0; i < n; i++) {
        testing_want_equal(t, maps_get(&m, i), i * 10);
    }

    // Overwrite every 5th key.
    for (so_int i = 0; i < n; i += 5) {
        maps_set(&m, i, i * 100);
    }
    testing_want_equal(t, maps_len(&m), n);

    // Delete every 3rd key (stresses backward shift across full collision chain).
    for (so_int i = 0; i < n; i += 3) {
        maps_delete(&m, i);
    }
    for (so_int i = 0; i < n; i++) {
        bool ok = false;
        so_int v = maps_lookup(&m, i, &ok);
        if (i % 3 == 0) {
            testing_want_equal(t, ok, false);
        } else {
            testing_want_equal(t, ok, true);
            testing_want_equal(t, v, i % 5 == 0 ? i * 100 : i * 10);
        }
    }

    // Delete the rest.
    for (so_int i = 0; i < n; i++) {
        maps_delete(&m, i);
    }
    testing_want_equal(t, maps_len(&m), 0);

    maps_free(&m);
}

static void test_builtin_types(testing_t* t) {
    mem_allocator* a = testing_allocator(t);

    {
        bool_map m = maps_new(bool_map, a, 0);
        maps_set(&m, false, 1);
        maps_set(&m, true, 2);
        testing_want_equal(t, maps_len(&m), 2);
        testing_want_equal(t, maps_get(&m, false), 1);
        testing_want_equal(t, maps_get(&m, true), 2);
        maps_free(&m);
    }
    {
        char_map m = maps_new(char_map, a, 0);
        maps_set(&m, 'a', 1);
        maps_set(&m, 'z', 2);
        testing_want_equal(t, maps_get(&m, 'a'), 1);
        testing_want_equal(t, maps_get(&m, 'z'), 2);
        maps_free(&m);
    }
    {
        schar_map m = maps_new(schar_map, a, 0);
        maps_set(&m, (signed char)-128, 1);
        maps_set(&m, (signed char)127, 2);
        testing_want_equal(t, maps_get(&m, (signed char)-128), 1);
        testing_want_equal(t, maps_get(&m, (signed char)127), 2);
        maps_free(&m);
    }
    {
        uchar_map m = maps_new(uchar_map, a, 0);
        maps_set(&m, (unsigned char)0, 1);
        maps_set(&m, (unsigned char)255, 2);
        testing_want_equal(t, maps_get(&m, (unsigned char)255), 2);
        maps_free(&m);
    }
    {
        short_map m = maps_new(short_map, a, 0);
        maps_set(&m, (short)-32000, 1);
        testing_want_equal(t, maps_get(&m, (short)-32000), 1);
        maps_free(&m);
    }
    {
        ushort_map m = maps_new(ushort_map, a, 0);
        maps_set(&m, (unsigned short)65535, 1);
        testing_want_equal(t, maps_get(&m, (unsigned short)65535), 1);
        maps_free(&m);
    }
    {
        cint_map m = maps_new(cint_map, a, 0);
        maps_set(&m, -42, 1);
        testing_want_equal(t, maps_get(&m, -42), 1);
        maps_free(&m);
    }
    {
        uint_map m = maps_new(uint_map, a, 0);
        maps_set(&m, 0xdeadbeefU, 1);
        testing_want_equal(t, maps_get(&m, 0xdeadbeefU), 1);
        maps_free(&m);
    }
    {
        long_map m = maps_new(long_map, a, 0);
        maps_set(&m, -123456L, 1);
        testing_want_equal(t, maps_get(&m, -123456L), 1);
        maps_free(&m);
    }
    {
        ulong_map m = maps_new(ulong_map, a, 0);
        maps_set(&m, 123456UL, 1);
        testing_want_equal(t, maps_get(&m, 123456UL), 1);
        maps_free(&m);
    }
    {
        llong_map m = maps_new(llong_map, a, 0);
        maps_set(&m, -9000000000000LL, 1);
        testing_want_equal(t, maps_get(&m, -9000000000000LL), 1);
        maps_free(&m);
    }
    {
        ullong_map m = maps_new(ullong_map, a, 0);
        maps_set(&m, 18000000000000ULL, 1);
        testing_want_equal(t, maps_get(&m, 18000000000000ULL), 1);
        maps_free(&m);
    }
    {
        int x = 1, y = 2;
        ptr_map m = maps_new(ptr_map, a, 0);
        maps_set(&m, NULL, 10);
        maps_set(&m, &x, 20);
        maps_set(&m, &y, 30);
        testing_want_equal(t, maps_get(&m, NULL), 10);
        testing_want_equal(t, maps_get(&m, &x), 20);
        testing_want_equal(t, maps_get(&m, &y), 30);
        maps_free(&m);
    }
    {
        const int x = 1, y = 2;
        cptr_map m = maps_new(cptr_map, a, 0);
        maps_set(&m, NULL, 10);
        maps_set(&m, &x, 20);
        maps_set(&m, &y, 30);
        testing_want_equal(t, maps_get(&m, NULL), 10);
        testing_want_equal(t, maps_get(&m, &x), 20);
        testing_want_equal(t, maps_get(&m, &y), 30);
        maps_free(&m);
    }
}

static void test_floats(testing_t* t) {
    mem_allocator* a = testing_allocator(t);

    // float
    {
        float_map m = maps_new(float_map, a, 0);
        float pos_zero = 0.0f;
        float neg_zero = -0.0f;
        float nan_val = __builtin_nanf("");
        float inf_val = __builtin_inff();

        maps_set(&m, neg_zero, 1);
        testing_want_equal(t, maps_get(&m, pos_zero), 1);
        maps_set(&m, pos_zero, 2);
        testing_want_equal(t, maps_len(&m), 1);
        testing_want_equal(t, maps_get(&m, neg_zero), 2);
        maps_delete(&m, neg_zero);
        testing_want_equal(t, maps_len(&m), 0);

        maps_set(&m, inf_val, 3);
        maps_set(&m, -inf_val, 4);
        testing_want_equal(t, maps_get(&m, inf_val), 3);
        testing_want_equal(t, maps_get(&m, -inf_val), 4);

        // NaN != NaN: each insert adds a distinct entry; lookup never finds it.
        maps_set(&m, nan_val, 10);
        maps_set(&m, nan_val, 20);
        testing_want_equal(t, maps_len(&m), 4);
        testing_want_equal(t, maps_has(&m, nan_val), false);

        // Trigger growth and verify NaN entries survive rehash.
        for (int i = 0; i < 30; i++) {
            maps_set(&m, (float)(i + 1), i);
        }
        int nan_count = 0;
        int nan_sum = 0;
        maps_iter it = maps_range(&m);
        while (maps_iter_next(&it)) {
            float k = maps_iter_key(&m, &it);
            if (k != k) {
                nan_count++;
                nan_sum += maps_iter_val(&m, &it);
            }
        }
        testing_want_equal(t, nan_count, 2);
        testing_want_equal(t, nan_sum, 30);

        maps_free(&m);
    }

    // double
    {
        double_map m = maps_new(double_map, a, 0);
        double pos_zero = 0.0;
        double neg_zero = -0.0;
        double nan_val = __builtin_nan("");
        double inf_val = __builtin_inf();

        maps_set(&m, neg_zero, 11);
        testing_want_equal(t, maps_get(&m, pos_zero), 11);
        maps_set(&m, pos_zero, 22);
        testing_want_equal(t, maps_len(&m), 1);

        maps_set(&m, inf_val, 33);
        maps_set(&m, -inf_val, 44);
        testing_want_equal(t, maps_get(&m, inf_val), 33);
        testing_want_equal(t, maps_get(&m, -inf_val), 44);

        maps_set(&m, nan_val, 5);
        maps_set(&m, nan_val, 6);
        testing_want_equal(t, maps_len(&m), 5);
        testing_want_equal(t, maps_has(&m, nan_val), false);

        maps_free(&m);
    }
}

typedef struct {
    int32_t x;
    int64_t y;
} padded_key;

typedef struct {
    _Alignas(16) so_byte data[100];
} big_val;

maps_define(custom_map, padded_key, big_val);

static uint64_t hash_padded_key(const void* key, uint64_t seed) {
    const padded_key* p = key;
    so_byte buf[12];
    memcpy(buf, &p->x, 4);
    memcpy(buf + 4, &p->y, 8);
    return maps_hash(so_make_slice(so_bytes, buf), seed);
}

static bool eq_padded_key(const void* a, const void* b) {
    const padded_key* pa = a;
    const padded_key* pb = b;
    return pa->x == pb->x && pa->y == pb->y;
}

static void test_custom_struct_and_large_val(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    custom_map m = maps_new_func(custom_map, a, 0, hash_padded_key, eq_padded_key);

    for (int32_t i = 0; i < 40; i++) {
        padded_key k;
        memset(&k, 0xaa, sizeof(k));  // dirty padding bytes
        k.x = i;
        k.y = (int64_t)i * 1000;
        big_val v = {0};
        for (so_int j = 0; j < 100; j++) {
            v.data[j] = (so_byte)((i + j) & 0xff);
        }
        maps_set(&m, k, v);
    }

    testing_want_equal(t, maps_len(&m), 40);
    testing_want_equal(t, (uintptr_t)m.vals % 16, 0);

    for (int32_t i = 0; i < 40; i++) {
        padded_key k;
        memset(&k, 0x55, sizeof(k));  // different padding bytes
        k.x = i;
        k.y = (int64_t)i * 1000;
        bool ok = false;
        big_val v = maps_lookup(&m, k, &ok);
        testing_want_equal(t, ok, true);
        bool match = true;
        for (so_int j = 0; j < 100; j++) {
            if (v.data[j] != (so_byte)((i + j) & 0xff)) {
                match = false;
                break;
            }
        }
        testing_want_true(t, match);
    }

    maps_free(&m);
}

static void check_const_map(testing_t* t, const int_map* m) {
    testing_want_equal(t, maps_len(m), 3);
    testing_want_equal(t, maps_has(m, 2), true);
    testing_want_equal(t, maps_get(m, 2), 20);
    bool ok = false;
    testing_want_equal(t, maps_lookup(m, 3, &ok), 30);
    testing_want_equal(t, ok, true);

    so_int sum = 0;
    maps_iter it = maps_range(m);
    while (maps_iter_next(&it)) {
        sum += maps_iter_key(m, &it) + maps_iter_val(m, &it);
    }
    testing_want_equal(t, sum, (1 + 2 + 3) + (10 + 20 + 30));
}

static void test_const_map(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    int_map m = maps_new(int_map, a, 0);
    maps_set(&m, 1, 10);
    maps_set(&m, 2, 20);
    maps_set(&m, 3, 30);
    check_const_map(t, &m);
    maps_free(&m);
}

static void test_iter(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    int_map m = maps_new(int_map, a, 0);

    // Empty allocated map.
    maps_iter it = maps_range(&m);
    testing_want_equal(t, maps_iter_next(&it), false);
    testing_want_equal(t, maps_iter_next(&it), false);

    // Populate and delete some entries.
    enum { n = 64 };
    for (so_int i = 0; i < n; i++) {
        maps_set(&m, i, i * 2 + 5);
    }
    for (so_int i = 0; i < n; i += 4) {
        maps_delete(&m, i);
    }

    bool seen[n] = {0};
    so_int count = 0;
    it = maps_range(&m);
    while (maps_iter_next(&it)) {
        so_int k = maps_iter_key(&m, &it);
        so_int v = maps_iter_val(&m, &it);
        testing_want_true(t, 0 <= k && k < n);
        testing_want_true(t, k % 4 != 0);
        testing_want_equal(t, v, k * 2 + 5);
        testing_want_equal(t, seen[k], false);
        seen[k] = true;
        count++;
    }
    testing_want_equal(t, count, maps_len(&m));
    testing_want_equal(t, maps_iter_next(&it), false);

    // Invalid iterator checks (panics on assert).
    maps_iter fresh = maps_range(&m);
    testing_want_panic(t, maps_iter_key(&m, &fresh));
    testing_want_panic(t, maps_iter_val(&m, &fresh));
    testing_want_panic(t, maps_iter_key(&m, &it));
    testing_want_panic(t, maps_iter_val(&m, &it));

    // Wrong map passed to iter_key / iter_val.
    int_map other = maps_new(int_map, a, 0);
    maps_set(&other, 1, 1);
    maps_iter valid = maps_range(&m);
    testing_want_true(t, maps_iter_next(&valid));
    testing_want_panic(t, maps_iter_key(&other, &valid));
    testing_want_panic(t, maps_iter_val(&other, &valid));

    maps_free(&other);
    maps_free(&m);
}

static void test_maps_hash(testing_t* t) {
    so_byte buf[64];
    for (so_int i = 0; i < so_countof(buf); i++) {
        buf[i] = (so_byte)(i + 1);
    }

    // Exercise every length branch (0, 1..3, 4..16, >16) and seed sensitivity.
    so_int lens[] = {0, 1, 2, 3, 4, 7, 8, 15, 16, 17, 31, 32, 64};
    for (so_int i = 0; i < so_countof(lens); i++) {
        so_bytes p = {buf, lens[i], so_countof(buf)};
        uint64_t h1 = maps_hash(p, 1);
        uint64_t h2 = maps_hash(p, 1);
        uint64_t h3 = maps_hash(p, 2);
        testing_want_equal(t, h1, h2);
        testing_want_true(t, h1 != h3);
    }

    // Flipping a byte changes the hash.
    so_bytes p = {buf, 33, so_countof(buf)};
    uint64_t orig = maps_hash(p, 42);
    buf[16] ^= 1;
    uint64_t changed = maps_hash(p, 42);
    testing_want_true(t, orig != changed);
}

static const testing_test tests[] = {
    {"basic_int", test_basic_int},
    {"basic_string", test_basic_string},
    {"zero_map", test_zero_map},
    {"alloc_behavior", test_alloc_behavior},
    {"clear_and_free", test_clear_and_free},
    {"growth_and_delete", test_growth_and_delete},
    {"hash_collisions", test_hash_collisions},
    {"builtin_types", test_builtin_types},
    {"floats", test_floats},
    {"custom_struct_and_large_val", test_custom_struct_and_large_val},
    {"const_map", test_const_map},
    {"iter", test_iter},
    {"maps_hash", test_maps_hash},
};

const testing_suite maps_tests = {"maps", tests, so_countof(tests)};
