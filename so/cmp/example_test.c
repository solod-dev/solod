#include "so/cmp/cmp.h"
#include "so/testing/testing.h"

static void example_compare(testing_t* t) {
    // Compare any two values of an ordered type.
    testing_want_equal(t, cmp_compare(1, 2), -1);
    testing_want_equal(t, cmp_compare(so_str("b"), so_str("a")), 1);
    testing_want_true(t, cmp_less(2.5, 3.0));

    // A NaN sorts before any other number, and equals another NaN.
    double nan = __builtin_nan("");
    testing_want_equal(t, cmp_compare(nan, -__builtin_inf()), -1);
    testing_want_equal(t, cmp_compare(nan, nan), 0);
}

typedef struct {
    so_string name;
    int age;
} person;

// person_compare orders people by age, then by name.
static int person_compare(const void* a, const void* b) {
    const person* p = a;
    const person* q = b;
    int c = cmp_compare(p->age, q->age);
    if (c != 0) return c;
    return cmp_compare(p->name, q->name);
}

static void example_func(testing_t* t) {
    // A cmp_func for an ordered type.
    cmp_func f = cmp_func_for(so_int);
    so_int x = 1, y = 2;
    testing_want_equal(t, f(&x, &y), -1);

    // A custom cmp_func for a struct.
    person alice = {so_str("Alice"), 30};
    person bob = {so_str("Bob"), 30};
    person carol = {so_str("Carol"), 25};
    testing_want_equal(t, person_compare(&alice, &bob), -1);
    testing_want_equal(t, person_compare(&alice, &carol), 1);
}

static const testing_test tests[] = {
    {"compare", example_compare},
    {"func", example_func},
};

const testing_suite cmp_examples = {"cmp_examples", tests, so_countof(tests)};
