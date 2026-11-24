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

typedef struct {
    so_string s;
    so_int count;
    so_string want;
} repeat_case;
static const repeat_case repeat_cases[] = {
#include "so/strings/testdata/repeat.inc"
};

typedef struct {
    so_string s, old, new;
    so_int n;
    so_string want;
} replace_case;
static const replace_case replace_cases[] = {
#include "so/strings/testdata/replace.inc"
};

typedef struct {
    so_strings elems;
    so_string sep, want;
} join_case;
static const join_case join_cases[] = {
#include "so/strings/testdata/join.inc"
};

typedef struct {
    so_string s, sep;
    so_strings split, split_after;
} split_case;
static const split_case split_cases[] = {
#include "so/strings/testdata/split.inc"
};

typedef struct {
    bool (*f)(so_rune);
    so_string s;
    so_strings fields;
} fields_case;
static const fields_case fields_cases[] = {
#include "so/strings/testdata/fields.inc"
};

typedef struct {
    so_string s;
    so_strings lines;
} lines_case;
static const lines_case lines_cases[] = {
#include "so/strings/testdata/lines.inc"
};

typedef struct {
    so_string s;
    so_int n;
    const so_int* offsets;
    const so_rune* runes;
} runes_case;
static const runes_case runes_cases[] = {
#include "so/strings/testdata/runes.inc"
};

// want_seq checks that it yields want, as views of s, and then stays done.
static void want_seq(testing_t* t, strings_seq it, so_string s, so_strings want) {
    so_string part;
    so_int n = 0;
    while (strings_seq_next(&it, &part)) {
        if (n < want.len) testing_want_equal(t, part, want.data[n]);
        testing_want_true(t, part.len == 0 || (part.data >= s.data && part.data + part.len <= s.data + s.len));
        n++;
    }
    testing_want_equal(t, n, want.len);
    testing_want_equal(t, strings_seq_next(&it, &part), false);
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
    testing_want_true(t, trimmed.data == s.data + 2);
    so_string key, value;
    testing_want_true(t, strings_cut(trimmed, so_str(" = "), &key, &value));
    testing_want_true(t, key.data == s.data + 2);
    testing_want_true(t, value.data == s.data + 8);
    testing_want_equal(t, value, so_str("value"));
}

static void test_clone(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_string inputs[] = {so_str(""), so_str("a"), so_str("hello, 世界"), {NULL, 0}};
    for (so_int i = 0; i < so_countof(inputs); i++) {
        testing_row(t, i);
        so_string got = strings_clone(a, inputs[i]);
        testing_want_equal(t, got, inputs[i]);
        // Always fresh memory, even for an empty string.
        testing_want_true(t, got.data != NULL && got.data != inputs[i].data);
        mem_delete_string(a, got);
    }
}

static void test_repeat(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    for (so_int i = 0; i < so_countof(repeat_cases); i++) {
        testing_row(t, i);
        const repeat_case* c = &repeat_cases[i];
        so_string got = strings_repeat(a, c->s, c->count);
        testing_want_equal(t, got, c->want);
        mem_delete_string(a, got);
    }
}

static void test_repeat_long(testing_t* t) {
    // Results over the 8KB chunk limit, including a length that doesn't
    // divide it.
    mem_allocator* a = testing_allocator(t);
    struct {
        so_string s;
        so_int count;
    } cases[] = {{so_str("\0"), 1 << 16}, {so_str("1234567"), 3000}, {so_str("1234567"), 10000}, {so_str("x"), 8 * 1024 + 1}};
    for (so_int i = 0; i < so_countof(cases); i++) {
        testing_row(t, i);
        so_string s = cases[i].s;
        so_string got = strings_repeat(a, s, cases[i].count);
        testing_want_equal(t, got.len, s.len * cases[i].count);
        so_int bad = -1;
        for (so_int j = 0; j < got.len && bad < 0; j++) {
            if (got.data[j] != s.data[j % s.len]) bad = j;
        }
        testing_want_equal(t, bad, -1);
        mem_delete_string(a, got);
    }
}

static void test_repeat_panics(testing_t* t) {
    testing_want_panic(t, strings_repeat(&mem_system, so_str("-"), -1));
    testing_want_panic(t, strings_repeat(&mem_system, so_str("--"), -102));
    testing_want_panic(t, strings_repeat(&mem_system, so_str("ab"), PTRDIFF_MAX / 2 + 1));
}

static void test_join(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    for (so_int i = 0; i < so_countof(join_cases); i++) {
        testing_row(t, i);
        const join_case* c = &join_cases[i];
        so_string got = strings_join(a, c->elems, c->sep);
        testing_want_equal(t, got, c->want);
        mem_delete_string(a, got);
    }
}

static void test_replace(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    for (so_int i = 0; i < so_countof(replace_cases); i++) {
        testing_row(t, i);
        const replace_case* c = &replace_cases[i];
        so_string got = strings_replace(a, c->s, c->old, c->new, c->n);
        testing_want_equal(t, got, c->want);
        // Always fresh memory, even with nothing replaced.
        testing_want_true(t, got.data != c->s.data);
        mem_delete_string(a, got);
        if (c->n == -1) {
            got = strings_replace_all(a, c->s, c->old, c->new);
            testing_want_equal(t, got, c->want);
            mem_delete_string(a, got);
        }
    }
}

static void test_split_seq(testing_t* t) {
    for (so_int i = 0; i < so_countof(split_cases); i++) {
        testing_row(t, i);
        const split_case* c = &split_cases[i];
        want_seq(t, strings_split_seq(c->s, c->sep), c->s, c->split);
        want_seq(t, strings_split_after_seq(c->s, c->sep), c->s, c->split_after);
    }
}

static void test_fields_seq(testing_t* t) {
    for (so_int i = 0; i < so_countof(fields_cases); i++) {
        testing_row(t, i);
        const fields_case* c = &fields_cases[i];
        strings_seq it = c->f ? strings_fields_func_seq(c->s, c->f) : strings_fields_seq(c->s);
        want_seq(t, it, c->s, c->fields);
    }
}

static void test_lines(testing_t* t) {
    for (so_int i = 0; i < so_countof(lines_cases); i++) {
        testing_row(t, i);
        const lines_case* c = &lines_cases[i];
        want_seq(t, strings_lines(c->s), c->s, c->lines);
    }
}

static void test_seq_null_part(testing_t* t) {
    // part may be NULL, for example to count the parts.
    strings_seq it = strings_split_seq(so_str("a,b,c"), so_str(","));
    so_int n = 0;
    while (strings_seq_next(&it, NULL)) n++;
    testing_want_equal(t, n, 3);
}

static void test_runes_seq(testing_t* t) {
    for (so_int k = 0; k < so_countof(runes_cases); k++) {
        testing_row(t, k);
        const runes_case* c = &runes_cases[k];
        strings_rune_seq it = strings_runes_seq(c->s);
        so_int i, n = 0;
        so_rune r;
        while (strings_rune_seq_next(&it, &i, &r)) {
            if (n < c->n) {
                testing_want_equal(t, i, c->offsets[n]);
                testing_want_equal(t, r, c->runes[n]);
            }
            n++;
        }
        testing_want_equal(t, n, c->n);
        testing_want_equal(t, strings_rune_seq_next(&it, &i, &r), false);
    }
}

static void test_runes_seq_null(testing_t* t) {
    // i and r may be NULL, for example to count the runes.
    so_string s = so_str("a\xffé世");
    strings_rune_seq it = strings_runes_seq(s);
    so_int n = 0;
    while (strings_rune_seq_next(&it, NULL, NULL)) n++;
    testing_want_equal(t, n, utf8_rune_count_in_string(s));

    it = strings_runes_seq(s);
    so_rune r;
    so_rune want[] = {'a', utf8_rune_error, 0xe9, 0x4e16};
    for (n = 0; strings_rune_seq_next(&it, NULL, &r); n++) testing_want_equal(t, r, want[n]);
    testing_want_equal(t, n, 4);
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

typedef struct {
    so_string s, upper, lower, title;
} case_case;
static const case_case case_cases[] = {
#include "so/strings/testdata/case.inc"
};

// want_fresh checks that got equals want and is fresh memory, then frees it.
static void want_fresh(testing_t* t, mem_allocator* a, so_string got, so_string want, so_string s) {
    testing_want_equal(t, got, want);
    testing_want_true(t, got.data != NULL && got.data != s.data);
    mem_delete_string(a, got);
}

static void test_case(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    for (so_int i = 0; i < so_countof(case_cases); i++) {
        testing_row(t, i);
        const case_case* c = &case_cases[i];
        want_fresh(t, a, strings_to_upper(a, c->s), c->upper, c->s);
        want_fresh(t, a, strings_to_lower(a, c->s), c->lower, c->s);
        want_fresh(t, a, strings_to_title(a, c->s), c->title, c->s);
    }
}

// The mappings named in map.inc (Go's TestMap, plus a few more).
static so_rune identity(so_rune r) { return r; }
static so_rune rot13(so_rune r) {
    if (r >= 'a' && r <= 'z') return (r - 'a' + 13) % 26 + 'a';
    if (r >= 'A' && r <= 'Z') return (r - 'A' + 13) % 26 + 'A';
    return r;
}
static so_rune max_rune(so_rune r) { return unicode_max_rune; }
static so_rune min_rune(so_rune r) { return 'a'; }
static so_rune drop_space(so_rune r) { return unicode_is_space(r) ? -1 : r; }
static so_rune drop_non_ascii(so_rune r) { return r >= utf8_rune_self ? -1 : r; }
static so_rune swap_ends(so_rune r) {
    if (r == utf8_rune_self) return unicode_max_rune;
    if (r == unicode_max_rune) return utf8_rune_self;
    return r;
}
static so_rune to_invalid(so_rune r) {
    if (r == 'x') return 0xD800;
    if (r == 'y') return unicode_max_rune + 1;
    return r;
}

typedef struct {
    so_rune (*mapping)(so_rune);
    so_string s, want;
} map_case;
static const map_case map_cases[] = {
#include "so/strings/testdata/map.inc"
};

static void test_map(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    for (so_int i = 0; i < so_countof(map_cases); i++) {
        testing_row(t, i);
        const map_case* c = &map_cases[i];
        want_fresh(t, a, strings_map(a, c->mapping, c->s), c->want, c->s);
    }
}

static const testing_test tests[] = {
    {"bytes_view", test_bytes_view},
    {"case", test_case},
    {"clone", test_clone},
    {"compare", test_compare},
    {"contains", test_contains},
    {"count", test_count},
    {"cut_alias", test_cut_alias},
    {"cut", test_cut},
    {"equal_fold", test_equal_fold},
    {"fields_seq", test_fields_seq},
    {"func", test_func},
    {"index_any", test_index_any},
    {"index_byte", test_index_byte},
    {"index_rune", test_index_rune},
    {"index", test_index},
    {"join", test_join},
    {"lines", test_lines},
    {"map", test_map},
    {"prefix", test_prefix},
    {"repeat_long", test_repeat_long},
    {"repeat_panics", test_repeat_panics},
    {"repeat", test_repeat},
    {"replace", test_replace},
    {"runes_seq_null", test_runes_seq_null},
    {"runes_seq", test_runes_seq},
    {"seq_null_part", test_seq_null_part},
    {"split_seq", test_split_seq},
    {"trim_space", test_trim_space},
    {"trim", test_trim},
    {"views", test_views},
};

const testing_suite strings_tests = {"strings", tests, so_countof(tests)};
