#include "so/maps/maps.h"
#include "so/testing/testing.h"

maps_define(str_int_map, so_string, so_int);
maps_define(str_set, so_string, bool);

static void example_basic(testing_t* t) {
    mem_allocator* a = testing_allocator(t);

    str_int_map ages = maps_new(str_int_map, a, 0);
    maps_set(&ages, so_str("Alice"), 30);
    maps_set(&ages, so_str("Bob"), 25);

    testing_want_equal(t, maps_len(&ages), 2);
    testing_want_equal(t, maps_get(&ages, so_str("Alice")), 30);
    testing_want_equal(t, maps_get(&ages, so_str("Carol")), 0);

    // Use maps_lookup to distinguish a missing key from a zero value.
    bool ok = false;
    so_int age = maps_lookup(&ages, so_str("Bob"), &ok);
    testing_want_equal(t, ok, true);
    testing_want_equal(t, age, 25);

    maps_delete(&ages, so_str("Bob"));
    testing_want_equal(t, maps_has(&ages, so_str("Bob")), false);

    maps_free(&ages);
}

static void example_iter(testing_t* t) {
    mem_allocator* a = testing_allocator(t);

    str_int_map scores = maps_new(str_int_map, a, 3);
    maps_set(&scores, so_str("Alice"), 10);
    maps_set(&scores, so_str("Bob"), 20);
    maps_set(&scores, so_str("Carol"), 30);

    so_int total = 0;
    so_int count = 0;
    maps_iter it = maps_range(&scores);
    while (maps_iter_next(&it)) {
        so_string name = maps_iter_key(&scores, &it);
        so_int score = maps_iter_val(&scores, &it);
        testing_want_true(t, name.len > 0);
        total += score;
        count++;
    }
    testing_want_equal(t, count, 3);
    testing_want_equal(t, total, 60);

    maps_free(&scores);
}

static void example_set(testing_t* t) {
    mem_allocator* a = testing_allocator(t);

    // A map with bool values works as a set.
    str_set seen = maps_new(str_set, a, 0);
    maps_set(&seen, so_str("apple"), true);
    maps_set(&seen, so_str("banana"), true);

    testing_want_equal(t, maps_has(&seen, so_str("apple")), true);
    testing_want_equal(t, maps_has(&seen, so_str("cherry")), false);

    maps_free(&seen);
}

typedef struct {
    int32_t x;
    int32_t y;
} point;

maps_define(point_map, point, so_string);

static uint64_t hash_point(const void* key, uint64_t seed) {
    const point* p = key;
    so_byte buf[8];
    memcpy(buf, &p->x, 4);
    memcpy(buf + 4, &p->y, 4);
    return maps_hash(so_make_slice(so_bytes, buf), seed);
}

static bool eq_point(const void* a, const void* b) {
    const point* pa = a;
    const point* pb = b;
    return pa->x == pb->x && pa->y == pb->y;
}

static void example_custom_key(testing_t* t) {
    mem_allocator* a = testing_allocator(t);

    // Struct keys use maps_new_func with custom hash and equality functions.
    point_map labels = maps_new_func(point_map, a, 0, hash_point, eq_point);
    maps_set(&labels, ((point){0, 0}), so_str("origin"));
    maps_set(&labels, ((point){1, 2}), so_str("target"));

    testing_want_equal(t, maps_get(&labels, ((point){0, 0})), so_str("origin"));
    testing_want_equal(t, maps_get(&labels, ((point){1, 2})), so_str("target"));

    maps_free(&labels);
}

static const testing_test tests[] = {
    {"basic", example_basic},
    {"iter", example_iter},
    {"set", example_set},
    {"custom_key", example_custom_key},
};

const testing_suite maps_examples = {"maps_examples", tests, so_countof(tests)};
