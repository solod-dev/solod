#include "so/filepath/filepath.h"
#include "so/testing/testing.h"

#if __STDC_HOSTED__
#include "so/os/os.h"
#endif

// Test vectors come from Go's path/filepath on Unix and Windows
// (see gen/filepath).

typedef struct {
    so_string in, clean, dir, base, ext, vol, split_dir, split_file;
    bool is_abs;
    so_string to_slash, from_slash;
} path_case;
static const path_case path_cases[] = {
#if defined(_WIN32)
#include "so/filepath/testdata/windows_path.inc"
#else
#include "so/filepath/testdata/unix_path.inc"
#endif
};

typedef struct {
    so_string elems[4];
    so_int n;
    so_string want;
} join_case;
static const join_case join_cases[] = {
#if defined(_WIN32)
#include "so/filepath/testdata/windows_join.inc"
#else
#include "so/filepath/testdata/unix_join.inc"
#endif
};

typedef struct {
    so_string base, targ, want;
    so_error* err;
} rel_case;
static const rel_case rel_cases[] = {
#if defined(_WIN32)
#include "so/filepath/testdata/windows_rel.inc"
#else
#include "so/filepath/testdata/unix_rel.inc"
#endif
};

typedef so_string (*buffered_fn)(so_bytes, so_string);

// check_buffered checks a function that writes to a caller buffer of
// in.len + extra bytes: into a separate buffer, then in place.
static void check_buffered(testing_t* t, buffered_fn fn, so_int extra, so_string in, so_string want) {
    so_byte buf[64];
    so_assert(in.len + extra < so_countof(buf), "input too long");
    // A separate buffer of exactly in.len + extra bytes; the rest stays
    // untouched.
    memset(buf, 0xee, sizeof(buf));
    so_string got = fn((so_bytes){buf, in.len + extra, so_countof(buf)}, in);
    testing_want_equal(t, got, want);
    testing_want_true(t, got.data == buf);
    testing_want_equal(t, buf[in.len + extra], 0xee);
    // In place.
    so_byte own[64];
    memcpy(own, in.data, (size_t)in.len);
    got = fn((so_bytes){own, in.len + extra, in.len + extra}, (so_string){own, in.len});
    testing_want_equal(t, got, want);
}

static void test_clean(testing_t* t) {
    for (so_int i = 0; i < so_countof(path_cases); i++) {
        testing_row(t, i);
        const path_case* c = &path_cases[i];
        check_buffered(t, filepath_clean, 2, c->in, c->clean);
    }
}

static void test_dir(testing_t* t) {
    for (so_int i = 0; i < so_countof(path_cases); i++) {
        testing_row(t, i);
        const path_case* c = &path_cases[i];
        check_buffered(t, filepath_dir, 2, c->in, c->dir);
    }
}

static void test_slash(testing_t* t) {
    for (so_int i = 0; i < so_countof(path_cases); i++) {
        testing_row(t, i);
        const path_case* c = &path_cases[i];
        check_buffered(t, filepath_to_slash, 0, c->in, c->to_slash);
        check_buffered(t, filepath_from_slash, 0, c->in, c->from_slash);
    }
}

static void test_split(testing_t* t) {
    for (so_int i = 0; i < so_countof(path_cases); i++) {
        testing_row(t, i);
        const path_case* c = &path_cases[i];
        so_string dir, file;
        filepath_split(c->in, &dir, &file);
        testing_want_equal(t, dir, c->split_dir);
        testing_want_equal(t, file, c->split_file);
        // Both are views into the input.
        testing_want_true(t, dir.data == c->in.data);
        testing_want_true(t, file.data == c->in.data + dir.len);
    }
    // Either out-param may be NULL.
    so_string dir, file;
    filepath_split(so_str("a/b"), &dir, NULL);
    testing_want_equal(t, dir, so_str("a/"));
    filepath_split(so_str("a/b"), NULL, &file);
    testing_want_equal(t, file, so_str("b"));
}

static void test_views(testing_t* t) {
    for (so_int i = 0; i < so_countof(path_cases); i++) {
        testing_row(t, i);
        const path_case* c = &path_cases[i];
        testing_want_equal(t, filepath_base(c->in), c->base);
        testing_want_equal(t, filepath_ext(c->in), c->ext);
        so_string vol = filepath_volume_name(c->in);
        testing_want_equal(t, vol, c->vol);
        testing_want_true(t, vol.data == c->in.data);
        testing_want_equal(t, filepath_is_abs(c->in), c->is_abs);
    }
}

static void test_join(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    for (so_int i = 0; i < so_countof(join_cases); i++) {
        testing_row(t, i);
        const join_case* c = &join_cases[i];
        so_string got = filepath_join(a, (so_strings){(so_string*)c->elems, c->n, c->n});
        testing_want_equal(t, got, c->want);
        mem_delete_string(a, got);
    }
}

static void test_rel(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    for (so_int i = 0; i < so_countof(rel_cases); i++) {
        testing_row(t, i);
        const rel_case* c = &rel_cases[i];
        so_string got = so_str("unset");
        so_error* err = filepath_rel(a, c->base, c->targ, &got);
        testing_want_equal(t, err, c->err);
        if (err == NULL) {
            testing_want_equal(t, got, c->want);
            mem_delete_string(a, got);
        } else {
            testing_want_equal(t, got.len, 0);
        }
        // The result may be dropped.
        testing_want_equal(t, filepath_rel(a, c->base, c->targ, NULL), c->err);
    }
}

static void test_short_buffer(testing_t* t) {
    // The p.len + 2 rule holds on every platform.
    so_byte buf[8];
    testing_want_panic(t, filepath_clean((so_bytes){buf, 4, so_countof(buf)}, so_str("abc")));
    testing_want_panic(t, filepath_dir((so_bytes){buf, 4, so_countof(buf)}, so_str("abc")));
    testing_want_panic(t, filepath_to_slash((so_bytes){buf, 2, so_countof(buf)}, so_str("abc")));
    testing_want_panic(t, filepath_from_slash((so_bytes){buf, 2, so_countof(buf)}, so_str("abc")));
    // An empty path still gets "." in the buffer.
    so_string got = filepath_clean((so_bytes){buf, 2, so_countof(buf)}, so_str(""));
    testing_want_equal(t, got, so_str("."));
    testing_want_true(t, got.data == buf);
}

#if __STDC_HOSTED__

static void test_abs(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_byte wdbuf[os_max_path_len];
    so_string wd;
    if (!testing_want_equal(t, os_getwd(so_make_slice(so_bytes, wdbuf), &wd), NULL)) return;

    // The working directory, for "" and ".".
    so_string paths[] = {so_str(""), so_str("."), so_str("./")};
    for (size_t i = 0; i < so_countof(paths); i++) {
        testing_row(t, (so_int)i);
        so_string got;
        testing_want_equal(t, filepath_abs(a, paths[i], &got), NULL);
        testing_want_equal(t, got, wd);
        mem_delete_string(a, got);
    }
    testing_row(t, -1);

    // A relative path is joined to the working directory.
    so_string got;
    testing_want_equal(t, filepath_abs(a, so_str("a/../b/./c"), &got), NULL);
    so_string elems[] = {wd, so_str("b"), so_str("c")};
    so_string want = filepath_join(a, so_make_slice(so_strings, elems));
    testing_want_equal(t, got, want);
    testing_want_true(t, filepath_is_abs(got));
    mem_delete_string(a, want);

    // An absolute path is cleaned.
    so_string abs;
    testing_want_equal(t, filepath_abs(a, got, &abs), NULL);
    testing_want_equal(t, abs, got);
    mem_delete_string(a, abs);
    so_byte buf[os_max_path_len + 8];
    memcpy(buf, got.data, (size_t)got.len);
    memcpy(buf + got.len, "/x/..//", 7);
    testing_want_equal(t, filepath_abs(a, (so_string){buf, got.len + 7}, &abs), NULL);
    testing_want_equal(t, abs, got);
    mem_delete_string(a, abs);
    mem_delete_string(a, got);

#if defined(_WIN32)
    // A path rooted on the current drive gets its volume name.
    testing_want_equal(t, filepath_abs(a, so_str("\\x"), &abs), NULL);
    so_string vol = filepath_volume_name(wd);
    testing_want_equal(t, abs.len, vol.len + 2);
    testing_want_true(t, abs.len == vol.len + 2 && memcmp(abs.data, vol.data, (size_t)vol.len) == 0);
    mem_delete_string(a, abs);
#endif

    // The result may be dropped.
    testing_want_equal(t, filepath_abs(a, so_str("x"), NULL), NULL);
}

#endif  // __STDC_HOSTED__

static const testing_test tests[] = {
    {"clean", test_clean},
    {"dir", test_dir},
    {"slash", test_slash},
    {"split", test_split},
    {"views", test_views},
    {"join", test_join},
    {"rel", test_rel},
    {"short_buffer", test_short_buffer},
#if __STDC_HOSTED__
    {"abs", test_abs},
#endif
};

const testing_suite filepath_tests = {"filepath", tests, so_countof(tests)};
