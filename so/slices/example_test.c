#include "so/slices/slices.h"
#include "so/testing/testing.h"

so_define_slice(ints, int);

static void example_sort(testing_t* t) {
    // Sort a slice of an ordered type.
    int vals[] = {3, 1, 2};
    ints s = so_make_slice(ints, vals);
    slices_sort(s);
    testing_want_equal(t, vals[0], 1);
    testing_want_equal(t, vals[1], 2);
    testing_want_equal(t, vals[2], 3);
    testing_want_true(t, slices_is_sorted(s));

    // Strings sort bytewise.
    so_string names[] = {so_str("Carol"), so_str("Alice"), so_str("Bob")};
    so_strings ns = so_make_slice(so_strings, names);
    slices_sort(ns);
    testing_want_equal(t, names[0], so_str("Alice"));
    testing_want_equal(t, names[2], so_str("Carol"));
}

typedef struct {
    so_string name;
    int age;
} person;

so_define_slice(people, person);

// by_age compares people by age.
static int by_age(const void* a, const void* b) {
    const person* p = a;
    const person* q = b;
    return cmp_compare(p->age, q->age);
}

static void example_sort_func(testing_t* t) {
    person ps[] = {
        {so_str("Alice"), 30},
        {so_str("Bob"), 25},
        {so_str("Carol"), 30},
        {so_str("Dave"), 25},
    };
    people s = so_make_slice(people, ps);

    // A stable sort keeps the original order of people of the same age.
    slices_sort_stable_func(s, by_age);
    testing_want_equal(t, ps[0].name, so_str("Bob"));
    testing_want_equal(t, ps[1].name, so_str("Dave"));
    testing_want_equal(t, ps[2].name, so_str("Alice"));
    testing_want_equal(t, ps[3].name, so_str("Carol"));
    testing_want_true(t, slices_is_sorted_func(s, by_age));
}

static void example_min_max(testing_t* t) {
    int vals[] = {4, -2, 7, 0};
    ints s = so_make_slice(ints, vals);
    testing_want_equal(t, slices_min(s), -2);
    testing_want_equal(t, slices_max(s), 7);

    // The _func versions return the first of equal elements.
    person ps[] = {{so_str("Alice"), 30}, {so_str("Bob"), 25}, {so_str("Carol"), 25}};
    people p = so_make_slice(people, ps);
    testing_want_equal(t, slices_min_func(p, by_age).name, so_str("Bob"));
    testing_want_equal(t, slices_max_func(p, by_age).name, so_str("Alice"));
}

static void example_index(testing_t* t) {
    so_string names[] = {so_str("Alice"), so_str("Bob"), so_str("Carol")};
    so_strings s = so_make_slice(so_strings, names);
    testing_want_equal(t, slices_index(s, so_str("Bob")), 1);
    testing_want_equal(t, slices_index(s, so_str("Dave")), -1);
    testing_want_true(t, slices_contains(s, so_str("Carol")));
}

static void example_equal(testing_t* t) {
    int a[] = {1, 2, 3}, b[] = {1, 2, 3}, c[] = {1, 2};
    testing_want_true(t, slices_equal(so_make_slice(ints, a), so_make_slice(ints, b)));
    testing_want_true(t, !slices_equal(so_make_slice(ints, a), so_make_slice(ints, c)));

    // Empty and nil slices are equal.
    ints nil = {0};
    testing_want_true(t, slices_equal(nil, ((ints){a, 0, 0})));
}

static void example_append(testing_t* t) {
    mem_allocator* a = testing_allocator(t);

    // Append grows the slice as needed, starting from nil.
    ints s = {0};
    s = slices_append(a, s, 1, 2);
    s = slices_append(a, s, 3);

    // Extend appends another slice.
    int more[] = {4, 5};
    s = slices_extend(a, s, so_make_slice(ints, more));
    testing_want_equal(t, s.len, 5);
    testing_want_equal(t, s.data[4], 5);

    // Clone makes an independent copy.
    ints c = slices_clone(a, s);
    c.data[0] = 100;
    testing_want_equal(t, s.data[0], 1);

    mem_delete_slice(a, c);
    mem_delete_slice(a, s);
}

static const testing_test tests[] = {
    {"append", example_append},
    {"index", example_index},
    {"equal", example_equal},
    {"sort", example_sort},
    {"sort_func", example_sort_func},
    {"min_max", example_min_max},
};

const testing_suite slices_examples = {"slices_examples", tests, so_countof(tests)};
