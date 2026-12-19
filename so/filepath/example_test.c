#include "so/filepath/filepath.h"
#include "so/testing/testing.h"

static void example_join(testing_t* t) {
    mem_allocator* a = &mem_system;
    so_string aelems[] = {so_str("a"), so_str("b/../c"), so_str("d")};
    so_string p = filepath_join(a, so_make_slice(so_strings, aelems));
#if defined(_WIN32)
    testing_want_equal(t, p, so_str("a\\c\\d"));
#else
    testing_want_equal(t, p, so_str("a/c/d"));
#endif
    mem_delete_string(a, p);
}

static void example_clean(testing_t* t) {
    // The buffer needs 2 bytes more than the path.
    so_byte buf[64];
    so_bytes b = so_make_slice(so_bytes, buf);
    so_string p = filepath_clean(b, so_str("a//b/./../c/"));
    so_byte slashed[64];
    testing_want_equal(t, filepath_to_slash(so_make_slice(so_bytes, slashed), p), so_str("a/c"));
}

static void example_split(testing_t* t) {
    // Split, base, ext and volume_name return views into the path.
    so_string dir, file;
    filepath_split(so_str("static/myfile.css"), &dir, &file);
    testing_want_equal(t, dir, so_str("static/"));
    testing_want_equal(t, file, so_str("myfile.css"));
    testing_want_equal(t, filepath_base(so_str("a/b/")), so_str("b"));
    testing_want_equal(t, filepath_ext(so_str("a/b.tar.gz")), so_str(".gz"));
}

static void example_rel(testing_t* t) {
    mem_allocator* a = &mem_system;
    so_byte buf[64];
    so_string rel;
    so_error* err = filepath_rel(a, so_str("a/b"), so_str("a/c/d"), &rel);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, filepath_to_slash(so_make_slice(so_bytes, buf), rel), so_str("../c/d"));
    mem_delete_string(a, rel);

    // A relative path can't be made relative to an absolute one.
    err = filepath_rel(a, so_str("/a"), so_str("b"), &rel);
    testing_want_equal(t, err, &filepath_err_rel);
}

#if defined(_WIN32)
static void example_windows(testing_t* t) {
    // Windows paths have volume names, and either slash separates.
    so_byte buf[64];
    so_bytes b = so_make_slice(so_bytes, buf);
    testing_want_equal(t, filepath_volume_name(so_str("C:\\a\\b")), so_str("C:"));
    testing_want_equal(t, filepath_volume_name(so_str("\\\\host\\share\\x")), so_str("\\\\host\\share"));
    testing_want_equal(t, filepath_clean(b, so_str("C:/a/../b")), so_str("C:\\b"));
    // Cleaning keeps relative paths relative.
    testing_want_equal(t, filepath_clean(b, so_str("a/../c:")), so_str(".\\c:"));
    testing_want_true(t, filepath_is_abs(so_str("C:\\a")));
    testing_want_true(t, !filepath_is_abs(so_str("\\a")));
}
#endif

static const testing_test tests[] = {
    {"join", example_join},
    {"clean", example_clean},
    {"split", example_split},
    {"rel", example_rel},
#if defined(_WIN32)
    {"windows", example_windows},
#endif
};

const testing_suite filepath_examples = {"filepath_examples", tests, so_countof(tests)};
