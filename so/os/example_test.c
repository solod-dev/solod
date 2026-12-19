#if __STDC_HOSTED__

#include "so/bufio/bufio.h"
#include "so/fmt/fmt.h"
#include "so/os/os.h"
#include "so/testing/testing.h"

static void example_write_file(testing_t* t) {
    // Write a whole file at once, then read it back.
    so_string name = so_str("build/os_example_write.tmp");
    so_error* err = os_write_file(name, so_string_bytes(so_str("Hello, Gophers!")), 0644);
    testing_want_equal(t, err, NULL);

    // The data is allocated; the caller frees it.
    so_bytes data;
    err = os_read_file(&mem_system, name, &data);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, so_bytes_string(data), so_str("Hello, Gophers!"));
    mem_delete_slice(&mem_system, data);

    os_remove(name);
}

static void example_open_file(testing_t* t) {
    // Open a file for appending, creating it if needed.
    so_string name = so_str("build/os_example_append.tmp");
    os_file f;
    so_error* err = os_open_file(name, os_o_append | os_o_create | os_o_wronly, 0644, &f);
    testing_want_equal(t, err, NULL);

    // Files are io_writers, so fmt can print to them.
    err = fmt_fprintf(os_file_as_writer(&f), "%d little pigs\n", fmt_int(3));
    testing_want_equal(t, err, NULL);
    err = os_file_close(&f);
    testing_want_equal(t, err, NULL);

    // Read the file line by line.
    err = os_open(name, &f);
    testing_want_equal(t, err, NULL);
    so_byte abuf[64];
    bufio_scanner s = bufio_fixed_scanner(so_make_slice(so_bytes, abuf), os_file_as_reader(&f));
    testing_want_true(t, bufio_scanner_scan(&s));
    testing_want_equal(t, bufio_scanner_text(&s), so_str("3 little pigs"));
    testing_want_true(t, !bufio_scanner_scan(&s));
    os_file_close(&f);

    os_remove(name);
}

static void example_err_not_exist(testing_t* t) {
    // Errors are sentinels, compared by identity.
    os_file f;
    so_error* err = os_open(so_str("build/no-such-file.tmp"), &f);
    testing_want_equal(t, err, &os_err_not_exist);
}

static void example_stdout(testing_t* t) {
    // The standard streams are files too.
    os_file out = os_stdout();
    so_error* err = os_file_write_string(&out, so_str(""), NULL);
    testing_want_equal(t, err, NULL);
}

static const testing_test tests[] = {
    {"write_file", example_write_file},
    {"open_file", example_open_file},
    {"err_not_exist", example_err_not_exist},
    {"stdout", example_stdout},
};

const testing_suite os_examples = {"os_examples", tests, so_countof(tests)};

#endif  // __STDC_HOSTED__
