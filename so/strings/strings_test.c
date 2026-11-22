#include "so/strings/strings.h"
#include "so/testing/testing.h"
#include "so/unicode/unicode.h"
#include "so/utf8/utf8.h"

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

typedef struct {
    so_string s;
    so_rune r;
    so_int index;
} index_rune_case;
static const index_rune_case index_rune_cases[] = {
#include "so/strings/testdata/index_rune.inc"
};

typedef struct {
    so_string s, chars;
    so_int index, last_index;
} index_any_case;
static const index_any_case index_any_cases[] = {
#include "so/strings/testdata/index_any.inc"
};

typedef struct {
    so_string s, cutset, trim, left, right;
} trim_case;
static const trim_case trim_cases[] = {
#include "so/strings/testdata/trim.inc"
};

typedef struct {
    so_string s, want;
} trim_space_case;
static const trim_space_case trim_space_cases[] = {
#include "so/strings/testdata/trim_space.inc"
};

typedef struct {
    so_string s, affix;
    bool has_prefix, has_suffix;
    so_string trim_prefix, trim_suffix;
} prefix_case;
static const prefix_case prefix_cases[] = {
#include "so/strings/testdata/prefix.inc"
};

typedef struct {
    so_string s, sep, before, after;
    bool found;
} cut_case;
static const cut_case cut_cases[] = {
#include "so/strings/testdata/cut.inc"
};

// The predicates named in func.inc (Go's trimFuncTests).
static bool is_space(so_rune r) { return unicode_is_space(r); }
static bool is_digit(so_rune r) { return unicode_is_digit(r); }
static bool is_upper(so_rune r) { return unicode_is_upper(r); }
static bool not_space(so_rune r) { return !unicode_is_space(r); }
static bool not_digit(so_rune r) { return !unicode_is_digit(r); }
static bool is_valid_rune(so_rune r) { return r != utf8_rune_error; }
static bool not_valid_rune(so_rune r) { return r == utf8_rune_error; }

typedef struct {
    bool (*f)(so_rune);
    so_string s, trim, left, right;
    so_int index, last_index;
} func_case;
static const func_case func_cases[] = {
#include "so/strings/testdata/func.inc"
};

typedef struct {
    so_string s, t;
    bool want;
} equal_fold_case;
static const equal_fold_case equal_fold_cases[] = {
#include "so/strings/testdata/equal_fold.inc"
};

static void test_equal_fold(testing_t* t) {
    for (so_int i = 0; i < so_countof(equal_fold_cases); i++) {
        testing_row(t, i);
        const equal_fold_case* c = &equal_fold_cases[i];
        testing_want_equal(t, strings_equal_fold(c->s, c->t), c->want);
    }
}

static void test_index(testing_t* t) {
    for (so_int i = 0; i < so_countof(index_cases); i++) {
        testing_row(t, i);
        const index_case* c = &index_cases[i];
        testing_want_equal(t, strings_index(c->s, c->sep), c->index);
        testing_want_equal(t, strings_last_index(c->s, c->sep), c->last_index);
    }
}

static void test_contains(testing_t* t) {
    for (so_int i = 0; i < so_countof(index_cases); i++) {
        testing_row(t, i);
        const index_case* c = &index_cases[i];
        testing_want_equal(t, strings_contains(c->s, c->sep), c->index >= 0);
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

static void test_index_rune(testing_t* t) {
    for (so_int i = 0; i < so_countof(index_rune_cases); i++) {
        testing_row(t, i);
        const index_rune_case* c = &index_rune_cases[i];
        testing_want_equal(t, strings_index_rune(c->s, c->r), c->index);
        testing_want_equal(t, strings_contains_rune(c->s, c->r), c->index >= 0);
    }
}

static void test_index_any(testing_t* t) {
    for (so_int i = 0; i < so_countof(index_any_cases); i++) {
        testing_row(t, i);
        const index_any_case* c = &index_any_cases[i];
        testing_want_equal(t, strings_index_any(c->s, c->chars), c->index);
        testing_want_equal(t, strings_last_index_any(c->s, c->chars), c->last_index);
        testing_want_equal(t, strings_contains_any(c->s, c->chars), c->index >= 0);
    }
}

static void test_func(testing_t* t) {
    for (so_int i = 0; i < so_countof(func_cases); i++) {
        testing_row(t, i);
        const func_case* c = &func_cases[i];
        testing_want_equal(t, strings_index_func(c->s, c->f), c->index);
        testing_want_equal(t, strings_last_index_func(c->s, c->f), c->last_index);
        testing_want_equal(t, strings_contains_func(c->s, c->f), c->index >= 0);
        testing_want_equal(t, strings_trim_func(c->s, c->f), c->trim);
        testing_want_equal(t, strings_trim_left_func(c->s, c->f), c->left);
        testing_want_equal(t, strings_trim_right_func(c->s, c->f), c->right);
    }
}

static void test_trim(testing_t* t) {
    for (so_int i = 0; i < so_countof(trim_cases); i++) {
        testing_row(t, i);
        const trim_case* c = &trim_cases[i];
        testing_want_equal(t, strings_trim(c->s, c->cutset), c->trim);
        testing_want_equal(t, strings_trim_left(c->s, c->cutset), c->left);
        testing_want_equal(t, strings_trim_right(c->s, c->cutset), c->right);
    }
}

static void test_trim_space(testing_t* t) {
    for (so_int i = 0; i < so_countof(trim_space_cases); i++) {
        testing_row(t, i);
        const trim_space_case* c = &trim_space_cases[i];
        testing_want_equal(t, strings_trim_space(c->s), c->want);
    }
}

static void test_prefix(testing_t* t) {
    for (so_int i = 0; i < so_countof(prefix_cases); i++) {
        testing_row(t, i);
        const prefix_case* c = &prefix_cases[i];
        testing_want_equal(t, strings_has_prefix(c->s, c->affix), c->has_prefix);
        testing_want_equal(t, strings_has_suffix(c->s, c->affix), c->has_suffix);
        testing_want_equal(t, strings_trim_prefix(c->s, c->affix), c->trim_prefix);
        testing_want_equal(t, strings_trim_suffix(c->s, c->affix), c->trim_suffix);
        // cut_prefix and cut_suffix are trim_prefix and trim_suffix that also
        // report the match.
        so_string got;
        testing_want_equal(t, strings_cut_prefix(c->s, c->affix, &got), c->has_prefix);
        testing_want_equal(t, got, c->trim_prefix);
        testing_want_equal(t, strings_cut_suffix(c->s, c->affix, &got), c->has_suffix);
        testing_want_equal(t, got, c->trim_suffix);
        testing_want_equal(t, strings_cut_prefix(c->s, c->affix, NULL), c->has_prefix);
        testing_want_equal(t, strings_cut_suffix(c->s, c->affix, NULL), c->has_suffix);
    }
}

static void test_cut(testing_t* t) {
    for (so_int i = 0; i < so_countof(cut_cases); i++) {
        testing_row(t, i);
        const cut_case* c = &cut_cases[i];
        so_string before, after;
        testing_want_equal(t, strings_cut(c->s, c->sep, &before, &after), c->found);
        testing_want_equal(t, before, c->before);
        testing_want_equal(t, after, c->after);
        testing_want_equal(t, strings_cut(c->s, c->sep, NULL, NULL), c->found);
    }
}

static void test_cut_alias(testing_t* t) {
    // The out-params may point to the variable passed as s.
    so_string s = so_str("a,b,c");
    so_string first;
    testing_want_true(t, strings_cut(s, so_str(","), &first, &s));
    testing_want_equal(t, first, so_str("a"));
    testing_want_equal(t, s, so_str("b,c"));
    testing_want_true(t, strings_cut(s, so_str(","), &s, NULL));
    testing_want_equal(t, s, so_str("b"));
}

static void test_views(testing_t* t) {
    // Trim and cut return views into the input, not copies.
    so_string s = so_str("  key = value  ");
    so_string trimmed = strings_trim_space(s);
    testing_want_true(t, trimmed.ptr == s.ptr + 2);
    so_string key, value;
    testing_want_true(t, strings_cut(trimmed, so_str(" = "), &key, &value));
    testing_want_true(t, key.ptr == s.ptr + 2);
    testing_want_true(t, value.ptr == s.ptr + 8);
    testing_want_equal(t, value, so_str("value"));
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
    {"equal_fold", test_equal_fold},
    {"index_byte", test_index_byte},
    {"index", test_index},
    {"contains", test_contains},
    {"count", test_count},
    {"index_rune", test_index_rune},
    {"index_any", test_index_any},
    {"func", test_func},
    {"prefix", test_prefix},
    {"trim", test_trim},
    {"trim_space", test_trim_space},
    {"cut", test_cut},
    {"cut_alias", test_cut_alias},
    {"views", test_views},
    {"bytes_view", test_bytes_view},
};

const testing_suite strings_tests = {"strings", tests, so_countof(tests)};
