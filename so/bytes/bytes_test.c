#include "so/bytes/bytes.h"
#include "so/testing/testing.h"

// The bytes functions return the same values as their strings counterparts,
// so the value tests reuse the strings vectors (see gen/strings). Slice
// specifics (start, capacity) come from Go's bytes (see gen/bytes).

// b views the string s as bytes. The functions under test never write to
// their input, so viewing a literal is safe.
static so_bytes b(so_string s) {
    return (so_bytes){(so_byte*)s.data, s.len, s.len};
}

// want_bytes checks that got holds the same bytes as want.
#define want_bytes(t, got, want) testing_want_equal(t, so_string_from_bytes(got), want)

typedef struct {
    so_string a, b;
    so_int want;
} compare_case;
static const compare_case compare_cases[] = {
#include "so/strings/testdata/compare.inc"
};

static void test_compare(testing_t* t) {
    for (so_int i = 0; i < so_countof(compare_cases); i++) {
        testing_row(t, i);
        const compare_case* c = &compare_cases[i];
        testing_want_equal(t, bytes_compare(b(c->a), b(c->b)), c->want);
        testing_want_equal(t, bytes_equal(b(c->a), b(c->b)), c->want == 0);
    }
    // Nil and empty are the same.
    testing_want_true(t, bytes_equal((so_bytes){0}, b(so_str(""))));
    testing_want_equal(t, bytes_compare((so_bytes){0}, b(so_str(""))), 0);
}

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
        testing_want_equal(t, bytes_equal_fold(b(c->s), b(c->t)), c->want);
    }
}

typedef struct {
    so_string s, sep;
    so_int index, last_index, count;
} index_case;
static const index_case index_cases[] = {
#include "so/strings/testdata/index.inc"
};

static void test_index(testing_t* t) {
    for (so_int i = 0; i < so_countof(index_cases); i++) {
        testing_row(t, i);
        const index_case* c = &index_cases[i];
        testing_want_equal(t, bytes_index(b(c->s), b(c->sep)), c->index);
        testing_want_equal(t, bytes_last_index(b(c->s), b(c->sep)), c->last_index);
        testing_want_equal(t, bytes_count(b(c->s), b(c->sep)), c->count);
        testing_want_equal(t, bytes_contains(b(c->s), b(c->sep)), c->index >= 0);
    }
}

typedef struct {
    so_string s;
    so_byte c;
    so_int index, last_index;
} index_byte_case;
static const index_byte_case index_byte_cases[] = {
#include "so/strings/testdata/index_byte.inc"
};

static void test_index_byte(testing_t* t) {
    for (so_int i = 0; i < so_countof(index_byte_cases); i++) {
        testing_row(t, i);
        const index_byte_case* c = &index_byte_cases[i];
        testing_want_equal(t, bytes_index_byte(b(c->s), c->c), c->index);
        testing_want_equal(t, bytes_last_index_byte(b(c->s), c->c), c->last_index);
    }
}

typedef struct {
    so_string s, chars;
    so_int index, last_index;
} index_any_case;
static const index_any_case index_any_cases[] = {
#include "so/strings/testdata/index_any.inc"
};

static void test_index_any(testing_t* t) {
    for (so_int i = 0; i < so_countof(index_any_cases); i++) {
        testing_row(t, i);
        const index_any_case* c = &index_any_cases[i];
        testing_want_equal(t, bytes_index_any(b(c->s), c->chars), c->index);
        testing_want_equal(t, bytes_contains_any(b(c->s), c->chars), c->index >= 0);
    }
}

typedef struct {
    so_string s, affix;
    bool has_prefix, has_suffix;
    so_string trim_prefix, trim_suffix;
} prefix_case;
static const prefix_case prefix_cases[] = {
#include "so/strings/testdata/prefix.inc"
};

static void test_prefix(testing_t* t) {
    for (so_int i = 0; i < so_countof(prefix_cases); i++) {
        testing_row(t, i);
        const prefix_case* c = &prefix_cases[i];
        so_bytes s = b(c->s), affix = b(c->affix), got;
        testing_want_equal(t, bytes_has_prefix(s, affix), c->has_prefix);
        testing_want_equal(t, bytes_has_suffix(s, affix), c->has_suffix);
        want_bytes(t, bytes_trim_prefix(s, affix), c->trim_prefix);
        want_bytes(t, bytes_trim_suffix(s, affix), c->trim_suffix);
        testing_want_equal(t, bytes_cut_prefix(s, affix, &got), c->has_prefix);
        want_bytes(t, got, c->trim_prefix);
        testing_want_equal(t, bytes_cut_suffix(s, affix, &got), c->has_suffix);
        want_bytes(t, got, c->trim_suffix);
        // NULL out-params.
        testing_want_equal(t, bytes_cut_prefix(s, affix, NULL), c->has_prefix);
        testing_want_equal(t, bytes_cut_suffix(s, affix, NULL), c->has_suffix);
    }
}

typedef struct {
    so_string s, cutset, trim, left, right;
} trim_case;
static const trim_case trim_cases[] = {
#include "so/strings/testdata/trim.inc"
};

static void test_trim(testing_t* t) {
    for (so_int i = 0; i < so_countof(trim_cases); i++) {
        testing_row(t, i);
        const trim_case* c = &trim_cases[i];
        want_bytes(t, bytes_trim(b(c->s), c->cutset), c->trim);
        want_bytes(t, bytes_trim_left(b(c->s), c->cutset), c->left);
        want_bytes(t, bytes_trim_right(b(c->s), c->cutset), c->right);
    }
}

typedef struct {
    so_string s, want;
} trim_space_case;
static const trim_space_case trim_space_cases[] = {
#include "so/strings/testdata/trim_space.inc"
};

static void test_trim_space(testing_t* t) {
    for (so_int i = 0; i < so_countof(trim_space_cases); i++) {
        testing_row(t, i);
        const trim_space_case* c = &trim_space_cases[i];
        want_bytes(t, bytes_trim_space(b(c->s)), c->want);
    }
}

typedef struct {
    so_string s, sep, before, after;
    bool found;
} cut_case;
static const cut_case cut_cases[] = {
#include "so/strings/testdata/cut.inc"
};

static void test_cut(testing_t* t) {
    for (so_int i = 0; i < so_countof(cut_cases); i++) {
        testing_row(t, i);
        const cut_case* c = &cut_cases[i];
        so_bytes before, after;
        testing_want_equal(t, bytes_cut(b(c->s), b(c->sep), &before, &after), c->found);
        want_bytes(t, before, c->before);
        want_bytes(t, after, c->after);
        testing_want_equal(t, bytes_cut(b(c->s), b(c->sep), NULL, NULL), c->found);
    }
}

// The operations named in views.inc. Each returns one trim or cut result.
static so_bytes trim(so_bytes s, so_string arg) { return bytes_trim(s, arg); }
static so_bytes trim_left(so_bytes s, so_string arg) { return bytes_trim_left(s, arg); }
static so_bytes trim_right(so_bytes s, so_string arg) { return bytes_trim_right(s, arg); }
static so_bytes trim_space(so_bytes s, so_string arg) { return bytes_trim_space(s); }
static so_bytes trim_prefix(so_bytes s, so_string arg) { return bytes_trim_prefix(s, b(arg)); }
static so_bytes trim_suffix(so_bytes s, so_string arg) { return bytes_trim_suffix(s, b(arg)); }
static so_bytes cut_before(so_bytes s, so_string arg) {
    so_bytes before;
    bytes_cut(s, b(arg), &before, NULL);
    return before;
}
static so_bytes cut_after(so_bytes s, so_string arg) {
    so_bytes after;
    bytes_cut(s, b(arg), NULL, &after);
    return after;
}
static so_bytes cut_prefix(so_bytes s, so_string arg) {
    so_bytes after;
    bytes_cut_prefix(s, b(arg), &after);
    return after;
}
static so_bytes cut_suffix(so_bytes s, so_string arg) {
    so_bytes before;
    bytes_cut_suffix(s, b(arg), &before);
    return before;
}

typedef struct {
    so_bytes (*op)(so_bytes s, so_string arg);
    so_string s;
    bool s_nil;
    so_string arg;
    so_int off, len, cap;
} view_case;
static const view_case view_cases[] = {
#include "so/bytes/testdata/views.inc"
};

// spare is the extra capacity of each input slice, as in gen/bytes.
enum { spare = 3 };

static void test_views(testing_t* t) {
    for (so_int i = 0; i < so_countof(view_cases); i++) {
        testing_row(t, i);
        const view_case* c = &view_cases[i];
        so_byte buf[32] = {0};
        so_bytes s = {0};
        if (!c->s_nil) {
            memcpy(buf, c->s.data, (size_t)c->s.len);
            s = (so_bytes){buf, c->s.len, c->s.len + spare};
        }
        so_bytes got = c->op(s, c->arg);
        testing_want_equal(t, got.len, c->len);
        // An empty result has unspecified data and cap.
        if (c->len > 0) {
            testing_want_equal(t, got.data - buf, c->off);
            testing_want_equal(t, got.cap, c->cap);
        }
    }
}

static void test_clone(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_string inputs[] = {so_str(""), so_str("a"), so_str("hello, 世界")};
    for (so_int i = 0; i < so_countof(inputs); i++) {
        testing_row(t, i);
        so_bytes got = bytes_clone(a, b(inputs[i]));
        want_bytes(t, got, inputs[i]);
        testing_want_equal(t, got.cap, got.len);
        // Always fresh memory, even for an empty slice.
        testing_want_true(t, got.data != NULL && got.data != inputs[i].data);
        mem_delete_slice(a, got);
    }
    so_bytes got = bytes_clone(a, (so_bytes){0});
    testing_want_true(t, got.data != NULL && got.len == 0 && got.cap == 0);
    mem_delete_slice(a, got);
}

typedef struct {
    so_string s, old, new;
    so_int n;
    so_string want;
} replace_case;
static const replace_case replace_cases[] = {
#include "so/strings/testdata/replace.inc"
};

static void test_replace(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    for (so_int i = 0; i < so_countof(replace_cases); i++) {
        testing_row(t, i);
        const replace_case* c = &replace_cases[i];
        so_bytes got = bytes_replace(a, b(c->s), b(c->old), b(c->new), c->n);
        want_bytes(t, got, c->want);
        testing_want_equal(t, got.cap, got.len);
        testing_want_true(t, got.data != c->s.data);
        mem_delete_slice(a, got);
        if (c->n == -1) {
            got = bytes_replace_all(a, b(c->s), b(c->old), b(c->new));
            want_bytes(t, got, c->want);
            mem_delete_slice(a, got);
        }
    }
}

static const testing_test tests[] = {
    {"compare", test_compare},
    {"equal_fold", test_equal_fold},
    {"index", test_index},
    {"index_byte", test_index_byte},
    {"index_any", test_index_any},
    {"prefix", test_prefix},
    {"trim", test_trim},
    {"trim_space", test_trim_space},
    {"cut", test_cut},
    {"views", test_views},
    {"clone", test_clone},
    {"replace", test_replace},
};

const testing_suite bytes_tests = {"bytes", tests, so_countof(tests)};
