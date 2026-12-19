#include "so/path/path.h"
#include "so/testing/testing.h"

// Test vectors come from Go's path (see gen/path).

typedef struct {
    so_string in, clean, dir, base, ext, split_dir, split_file;
    bool is_abs;
} path_case;
static const path_case path_cases[] = {
#include "so/path/testdata/path.inc"
};

typedef struct {
    so_string elems[3];
    so_int n;
    so_string want;
} join_case;
static const join_case join_cases[] = {
#include "so/path/testdata/join.inc"
};

// check_buffered checks a function that writes to a caller buffer:
// into a separate buffer, then in place.
static void check_buffered(testing_t* t, so_string (*fn)(so_bytes, so_string), so_string in, so_string want) {
    so_byte buf[64];
    so_assert(in.len < so_countof(buf), "input too long");
    // A separate buffer of exactly in.len bytes; the rest stays untouched.
    memset(buf, 0xee, sizeof(buf));
    so_string got = fn((so_bytes){buf, in.len, so_countof(buf)}, in);
    testing_want_equal(t, got, want);
    if (in.len > 0) testing_want_true(t, got.data == buf);
    testing_want_equal(t, buf[in.len], 0xee);
    // In place.
    so_byte own[64];
    memcpy(own, in.data, (size_t)in.len);
    so_string p = {own, in.len};
    got = fn((so_bytes){own, in.len, in.len}, p);
    testing_want_equal(t, got, want);
}

static void test_clean(testing_t* t) {
    for (so_int i = 0; i < so_countof(path_cases); i++) {
        testing_row(t, i);
        const path_case* c = &path_cases[i];
        check_buffered(t, path_clean, c->in, c->clean);
        // Cleaning is idempotent.
        check_buffered(t, path_clean, c->clean, c->clean);
    }
}

static void test_dir(testing_t* t) {
    for (so_int i = 0; i < so_countof(path_cases); i++) {
        testing_row(t, i);
        const path_case* c = &path_cases[i];
        check_buffered(t, path_dir, c->in, c->dir);
    }
}

static void test_split(testing_t* t) {
    for (so_int i = 0; i < so_countof(path_cases); i++) {
        testing_row(t, i);
        const path_case* c = &path_cases[i];
        so_string dir, file;
        path_split(c->in, &dir, &file);
        testing_want_equal(t, dir, c->split_dir);
        testing_want_equal(t, file, c->split_file);
        // Both are views into the input.
        testing_want_true(t, dir.data == c->in.data);
        testing_want_true(t, file.data == c->in.data + dir.len);
    }
    // Either out-param may be NULL.
    so_string dir, file;
    path_split(so_str("a/b"), &dir, NULL);
    testing_want_equal(t, dir, so_str("a/"));
    path_split(so_str("a/b"), NULL, &file);
    testing_want_equal(t, file, so_str("b"));
}

static void test_base_ext_is_abs(testing_t* t) {
    for (so_int i = 0; i < so_countof(path_cases); i++) {
        testing_row(t, i);
        const path_case* c = &path_cases[i];
        testing_want_equal(t, path_base(c->in), c->base);
        testing_want_equal(t, path_ext(c->in), c->ext);
        testing_want_equal(t, path_is_abs(c->in), c->is_abs);
    }
}

static void test_join(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    for (so_int i = 0; i < so_countof(join_cases); i++) {
        testing_row(t, i);
        const join_case* c = &join_cases[i];
        so_strings elems = {(so_string*)c->elems, c->n, c->n};
        so_string got = path_join(a, elems);
        testing_want_equal(t, got, c->want);
        mem_delete_string(a, got);
    }
}

static void test_join_long(testing_t* t) {
    // Cleaning shrinks the result well below the joined length.
    mem_allocator* a = testing_allocator(t);
    so_string aelems[] = {so_str("a/b/c/d/e/f"), so_str("../../../../.."), so_str("./x/")};
    so_string got = path_join(a, so_make_slice(so_strings, aelems));
    testing_want_equal(t, got, so_str("a/x"));
    mem_delete_string(a, got);
}

static void test_short_buffer(testing_t* t) {
    so_byte buf[8];
    testing_want_panic(t, path_clean((so_bytes){buf, 2, so_countof(buf)}, so_str("abc")));
    testing_want_panic(t, path_dir((so_bytes){buf, 2, so_countof(buf)}, so_str("abc")));
    // An empty path needs no buffer.
    testing_want_equal(t, path_clean((so_bytes){0}, so_str("")), so_str("."));
    testing_want_equal(t, path_dir((so_bytes){0}, so_str("")), so_str("."));
}

static const testing_test tests[] = {
    {"clean", test_clean},
    {"dir", test_dir},
    {"split", test_split},
    {"base_ext_is_abs", test_base_ext_is_abs},
    {"join", test_join},
    {"join_long", test_join_long},
    {"short_buffer", test_short_buffer},
};

const testing_suite path_tests = {"path", tests, so_countof(tests)};
