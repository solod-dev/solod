#include "so/strings/strings.h"
#include "so/testing/testing.h"

// Test vectors come from Go's strings (see gen/strings).

typedef struct {
    so_string s, sep;
    so_int index, last_index, count;
} index_case;
static const index_case index_cases[] = {
#include "so/strings/testdata/index.inc"
};

typedef struct {
    so_string s;
    so_byte c;
    so_int index, last_index;
} index_byte_case;
static const index_byte_case index_byte_cases[] = {
#include "so/strings/testdata/index_byte.inc"
};

typedef struct {
    so_string a, b;
    so_int want;
} compare_case;
static const compare_case compare_cases[] = {
#include "so/strings/testdata/compare.inc"
};

static void test_index(testing_t* t) {
    for (so_int i = 0; i < so_countof(index_cases); i++) {
        testing_row(t, i);
        const index_case* c = &index_cases[i];
        testing_want_equal(t, strings_index(c->s, c->sep), c->index);
        testing_want_equal(t, strings_last_index(c->s, c->sep), c->last_index);
    }
}

static void test_count(testing_t* t) {
    for (so_int i = 0; i < so_countof(index_cases); i++) {
        testing_row(t, i);
        const index_case* c = &index_cases[i];
        testing_want_equal(t, strings_count(c->s, c->sep), c->count);
    }
}

static void test_index_byte(testing_t* t) {
    for (so_int i = 0; i < so_countof(index_byte_cases); i++) {
        testing_row(t, i);
        const index_byte_case* c = &index_byte_cases[i];
        testing_want_equal(t, strings_index_byte(c->s, c->c), c->index);
        testing_want_equal(t, strings_last_index_byte(c->s, c->c), c->last_index);
    }
}

static void test_compare(testing_t* t) {
    for (so_int i = 0; i < so_countof(compare_cases); i++) {
        testing_row(t, i);
        const compare_case* c = &compare_cases[i];
        testing_want_equal(t, strings_compare(c->a, c->b), c->want);
    }
}

static void test_bytes_view(testing_t* t) {
    // Callers with bytes pass a zero-copy view.
    so_byte buf[] = {'g', 'o', 'p', 'h', 'e', 'r'};
    so_bytes b = {buf, so_countof(buf), so_countof(buf)};
    testing_want_equal(t, strings_index(so_string_from_bytes(b), so_str("he")), 3);
    testing_want_equal(t, strings_index_byte(so_string_from_bytes(b), 'r'), 5);
}

static const testing_test tests[] = {
    {"compare", test_compare},
    {"index_byte", test_index_byte},
    {"index", test_index},
    {"count", test_count},
    {"bytes_view", test_bytes_view},
};

const testing_suite strings_tests = {"strings", tests, so_countof(tests)};
