#include "so/path/path.h"
#include "so/testing/testing.h"

static void example_clean(testing_t* t) {
    // The result goes to a buffer at least as long as the path.
    so_byte buf[64];
    so_bytes b = so_make_slice(so_bytes, buf);
    testing_want_equal(t, path_clean(b, so_str("a//c")), so_str("a/c"));
    testing_want_equal(t, path_clean(b, so_str("a/c/.")), so_str("a/c"));
    testing_want_equal(t, path_clean(b, so_str("a/c/b/..")), so_str("a/c"));
    testing_want_equal(t, path_clean(b, so_str("/../a/c")), so_str("/a/c"));
    testing_want_equal(t, path_clean(b, so_str("")), so_str("."));
}

static void example_clean_in_place(testing_t* t) {
    // The buffer may hold the path itself.
    so_byte buf[] = "/a/./b/../c/";
    so_string p = {buf, so_countof(buf) - 1};
    p = path_clean((so_bytes){buf, p.len, p.len}, p);
    testing_want_equal(t, p, so_str("/a/c"));
}

static void example_dir(testing_t* t) {
    so_byte buf[64];
    so_bytes b = so_make_slice(so_bytes, buf);
    testing_want_equal(t, path_dir(b, so_str("/a/b/c")), so_str("/a/b"));
    testing_want_equal(t, path_dir(b, so_str("a/b/c")), so_str("a/b"));
    testing_want_equal(t, path_dir(b, so_str("/a/")), so_str("/a"));
    testing_want_equal(t, path_dir(b, so_str("a/")), so_str("a"));
    testing_want_equal(t, path_dir(b, so_str("/")), so_str("/"));
    testing_want_equal(t, path_dir(b, so_str("")), so_str("."));
}

static void example_join(testing_t* t) {
    mem_allocator* a = &mem_system;
    so_string aelems[] = {so_str("a"), so_str("b/../c"), so_str("/d")};
    so_string p = path_join(a, so_make_slice(so_strings, aelems));
    testing_want_equal(t, p, so_str("a/c/d"));
    mem_delete_string(a, p);
}

static void example_split(testing_t* t) {
    // Split, base and ext return views into the path.
    so_string dir, file;
    path_split(so_str("static/myfile.css"), &dir, &file);
    testing_want_equal(t, dir, so_str("static/"));
    testing_want_equal(t, file, so_str("myfile.css"));
    testing_want_equal(t, path_base(so_str("/a/b/")), so_str("b"));
    testing_want_equal(t, path_ext(so_str("/a/b.tar.gz")), so_str(".gz"));
    testing_want_true(t, path_is_abs(so_str("/dev/null")));
}

static const testing_test tests[] = {
    {"clean", example_clean},
    {"clean_in_place", example_clean_in_place},
    {"dir", example_dir},
    {"join", example_join},
    {"split", example_split},
};

const testing_suite path_examples = {"path_examples", tests, so_countof(tests)};
