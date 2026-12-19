#if __STDC_HOSTED__

#include "so/bufio/bufio.h"
#include "so/fmt/fmt.h"
#include "so/os/os.h"
#include "so/testing/testing.h"

static void example_write_file(testing_t* t) {
    // Make a temporary directory for the example's files.
    so_byte dir_buf[os_max_path_len];
    so_string dir;
    so_error* err = os_mkdir_temp(so_make_slice(so_bytes, dir_buf), so_str(""), so_str("example"), &dir);
    testing_want_equal(t, err, NULL);

    // Write a whole file at once, then read it back.
    so_byte name_buf[os_max_path_len];
    so_string name = fmt_sprintf(so_make_slice(so_bytes, name_buf), "%s/hello.txt", fmt_str(dir));
    err = os_write_file(name, so_string_bytes(so_str("Hello, Gophers!")), 0644);
    testing_want_equal(t, err, NULL);

    // The data is allocated; the caller frees it.
    so_bytes data;
    err = os_read_file(&mem_system, name, &data);
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, so_bytes_string(data), so_str("Hello, Gophers!"));
    mem_delete_slice(&mem_system, data);

    os_remove(name);
    os_remove(dir);
}

static void example_open_file(testing_t* t) {
    // Create a new temporary file, then reopen it for appending.
    so_byte name_buf[os_max_path_len];
    so_string name;
    os_file f;
    so_error* err = os_create_temp(so_make_slice(so_bytes, name_buf), so_str(""), so_str("pigs_*.txt"), &f, &name);
    testing_want_equal(t, err, NULL);
    os_file_close(&f);
    err = os_open_file(name, os_o_append | os_o_wronly, 0644, &f);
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

static void example_create_temp(testing_t* t) {
    // Replace a file safely: write a temporary file next to it, then
    // rename it over the original.
    so_byte dir_buf[os_max_path_len];
    so_string dir;
    so_error* err = os_mkdir_temp(so_make_slice(so_bytes, dir_buf), so_str(""), so_str("example"), &dir);
    testing_want_equal(t, err, NULL);
    so_byte name_buf[os_max_path_len];
    so_string name = fmt_sprintf(so_make_slice(so_bytes, name_buf), "%s/config.txt", fmt_str(dir));
    os_write_file(name, so_string_bytes(so_str("old")), 0644);

    so_byte tmp_buf[os_max_path_len];
    so_string tmp_name;
    os_file f;
    err = os_create_temp(so_make_slice(so_bytes, tmp_buf), dir, so_str("config_*.tmp"), &f, &tmp_name);
    testing_want_equal(t, err, NULL);
    os_file_write_string(&f, so_str("new"), NULL);
    os_file_close(&f);
    err = os_rename(tmp_name, name);
    testing_want_equal(t, err, NULL);

    so_bytes data;
    os_read_file(&mem_system, name, &data);
    testing_want_equal(t, so_bytes_string(data), so_str("new"));
    mem_delete_slice(&mem_system, data);

    os_remove(name);
    os_remove(dir);
}

static void example_read_dir(testing_t* t) {
    so_byte dir_buf[os_max_path_len];
    so_string dir;
    so_error* err = os_mkdir_temp(so_make_slice(so_bytes, dir_buf), so_str(""), so_str("example"), &dir);
    testing_want_equal(t, err, NULL);
    so_byte path_buf[os_max_path_len];
    so_bytes path = so_make_slice(so_bytes, path_buf);
    os_write_file(fmt_sprintf(path, "%s/a.txt", fmt_str(dir)), (so_bytes){0}, 0644);
    os_write_file(fmt_sprintf(path, "%s/b.txt", fmt_str(dir)), (so_bytes){0}, 0644);
    os_mkdir(fmt_sprintf(path, "%s/sub", fmt_str(dir)), 0755);

    // Read the entries one at a time, without allocating. The order of
    // the entries is up to the system.
    os_dir d;
    err = os_open_dir(dir, &d);
    testing_want_equal(t, err, NULL);
    so_int files = 0, dirs = 0;
    os_dir_entry e;
    while (os_dir_next(&d, &e)) {
        if (os_file_mode_is_dir(e.type)) {
            dirs++;
        } else {
            files++;
        }
        // e.name is valid until the next call: copy it to keep it.
        os_remove(fmt_sprintf(path, "%s/%s", fmt_str(dir), fmt_str(e.name)));
    }
    testing_want_equal(t, os_dir_err(&d), NULL);
    os_dir_close(&d);
    testing_want_equal(t, files, 2);
    testing_want_equal(t, dirs, 1);

    os_remove(dir);
}

static void example_err_not_exist(testing_t* t) {
    // Errors are sentinels, compared by identity.
    os_file f;
    so_error* err = os_open(so_str("no-such-dir/no-such-file"), &f);
    testing_want_equal(t, err, &os_err_not_exist);
    err = os_mkdir(so_str("no-such-dir/dir"), 0755);
    testing_want_equal(t, err, &os_err_not_exist);
}

static void example_stdout(testing_t* t) {
    // The standard streams are files too.
    os_file out = os_stdout();
    so_error* err = os_file_write_string(&out, so_str(""), NULL);
    testing_want_equal(t, err, NULL);
}

static void example_env(testing_t* t) {
    // Values are copied into the caller's buffer.
    so_byte buf[64];
    so_error* err = os_setenv(so_str("SO_EXAMPLE_NAME"), so_str("gopher"));
    testing_want_equal(t, err, NULL);
    so_string name = os_getenv(so_make_slice(so_bytes, buf), so_str("SO_EXAMPLE_NAME"));
    testing_want_equal(t, name, so_str("gopher"));

    // os_lookup_env tells an unset variable from an empty one.
    os_unsetenv(so_str("SO_EXAMPLE_NAME"));
    err = os_lookup_env(so_make_slice(so_bytes, buf), so_str("SO_EXAMPLE_NAME"), &name);
    testing_want_equal(t, err, &os_err_not_exist);
}

static void example_getwd(testing_t* t) {
    // The buffer must hold at least os_max_path_len bytes.
    so_byte buf[os_max_path_len];
    so_string dir;
    so_error* err = os_getwd(so_make_slice(so_bytes, buf), &dir);
    testing_want_equal(t, err, NULL);
    testing_want_true(t, dir.len > 0);
}

static const testing_test tests[] = {
    {"write_file", example_write_file},
    {"open_file", example_open_file},
    {"create_temp", example_create_temp},
    {"read_dir", example_read_dir},
    {"err_not_exist", example_err_not_exist},
    {"env", example_env},
    {"getwd", example_getwd},
    {"stdout", example_stdout},
};

const testing_suite os_examples = {"os_examples", tests, so_countof(tests)};

#endif  // __STDC_HOSTED__
