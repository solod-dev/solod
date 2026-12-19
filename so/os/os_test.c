#if __STDC_HOSTED__

#include "so/io/io.h"
#include "so/os/os.h"
#include "so/testing/testing.h"

// Tests run from the repository root and keep their files in build/.
#define tmp_name(name) so_str("build/os_test_" name ".tmp")

// read_all reads f to the end into buf and returns the data.
static so_string read_all(testing_t* t, os_file* f, so_bytes buf) {
    so_int n = 0;
    so_error* err = io_read_full(os_file_as_reader(f), buf, &n);
    if (err != &io_eof && err != &io_err_unexpected_eof) testing_want_equal(t, err, &io_eof);
    return so_bytes_string(so_slice(buf, 0, n));
}

static void test_create_read(testing_t* t) {
    so_string name = tmp_name("create_read");
    os_file f;
    if (!testing_want_equal(t, os_create(name, &f), NULL)) return;
    so_int n = -1;
    testing_want_equal(t, os_file_write_string(&f, so_str("hello, "), &n), NULL);
    testing_want_equal(t, n, 7);
    testing_want_equal(t, os_file_write(&f, so_string_bytes(so_str("world")), NULL), NULL);
    testing_want_equal(t, os_file_sync(&f), NULL);
    testing_want_equal(t, os_file_close(&f), NULL);

    testing_want_equal(t, os_open(name, &f), NULL);
    so_byte abuf[8];
    so_bytes buf = so_make_slice(so_bytes, abuf);
    testing_want_equal(t, os_file_read(&f, buf, &n), NULL);
    testing_want_equal(t, so_bytes_string(so_slice(buf, 0, n)), so_str("hello, w"));
    testing_want_equal(t, os_file_read(&f, buf, &n), NULL);
    testing_want_equal(t, so_bytes_string(so_slice(buf, 0, n)), so_str("orld"));
    testing_want_equal(t, os_file_read(&f, buf, &n), &io_eof);
    testing_want_equal(t, n, 0);
    // An empty read does nothing, even at the end.
    testing_want_equal(t, os_file_read(&f, (so_bytes){0}, &n), NULL);
    testing_want_equal(t, n, 0);
    // A file opened for reading can't be written.
    testing_want_true(t, os_file_write_string(&f, so_str("x"), NULL) != NULL);
    testing_want_equal(t, os_file_close(&f), NULL);

    testing_want_equal(t, os_remove(name), NULL);
}

static void test_open_errors(testing_t* t) {
    os_file f = {.open = true};
    so_string missing = tmp_name("missing");
    testing_want_equal(t, os_open(missing, &f), &os_err_not_exist);
    testing_want_true(t, !f.open);
    testing_want_equal(t, os_open(so_str("build/no_such_dir/file"), &f), &os_err_not_exist);
    testing_want_equal(t, os_remove(missing), &os_err_not_exist);

    // Exclusive create of an existing file.
    so_string name = tmp_name("excl");
    os_file_mode perm = 0644;
    int flag = os_o_wronly | os_o_create | os_o_excl;
    testing_want_equal(t, os_open_file(name, flag, perm, &f), NULL);
    testing_want_equal(t, os_file_close(&f), NULL);
    testing_want_equal(t, os_open_file(name, flag, perm, &f), &os_err_exist);
    testing_want_equal(t, os_remove(name), NULL);

    // Invalid names and flags.
    so_byte nul[] = {'a', 0, 'b'};
    testing_want_equal(t, os_open(so_bytes_string(so_make_slice(so_bytes, nul)), &f), &os_err_invalid);
    static so_byte long_name[os_max_path_len + 1];
    memset(long_name, 'a', sizeof(long_name));
    testing_want_equal(t, os_open(so_bytes_string(so_make_slice(so_bytes, long_name)), &f), &os_err_invalid);
    testing_want_equal(t, os_remove(so_bytes_string(so_make_slice(so_bytes, nul))), &os_err_invalid);
    testing_want_equal(t, os_open_file(name, os_o_wronly | os_o_rdwr, perm, &f), &os_err_invalid);
    testing_want_equal(t, os_open_file(name, 0x1000, perm, &f), &os_err_invalid);
}

static void test_open_file_flags(testing_t* t) {
    so_string name = tmp_name("flags");
    os_file_mode perm = 0644;
    so_byte abuf[32];
    so_bytes buf = so_make_slice(so_bytes, abuf);
    os_file f;

    // Write-only without truncation overwrites in place.
    testing_want_equal(t, os_write_file(name, so_string_bytes(so_str("hello")), perm), NULL);
    testing_want_equal(t, os_open_file(name, os_o_wronly, perm, &f), NULL);
    testing_want_equal(t, os_file_write_string(&f, so_str("J"), NULL), NULL);
    testing_want_equal(t, os_file_close(&f), NULL);
    testing_want_equal(t, os_open(name, &f), NULL);
    testing_want_equal(t, read_all(t, &f, buf), so_str("Jello"));
    testing_want_equal(t, os_file_close(&f), NULL);

    // Append.
    testing_want_equal(t, os_open_file(name, os_o_wronly | os_o_append, perm, &f), NULL);
    testing_want_equal(t, os_file_write_string(&f, so_str(" world"), NULL), NULL);
    testing_want_equal(t, os_file_close(&f), NULL);
    testing_want_equal(t, os_open(name, &f), NULL);
    testing_want_equal(t, read_all(t, &f, buf), so_str("Jello world"));
    testing_want_equal(t, os_file_close(&f), NULL);

    // Truncate.
    testing_want_equal(t, os_open_file(name, os_o_rdwr | os_o_trunc, perm, &f), NULL);
    testing_want_equal(t, read_all(t, &f, buf), so_str(""));
    testing_want_equal(t, os_file_write_string(&f, so_str("bye"), NULL), NULL);
    testing_want_equal(t, os_file_close(&f), NULL);
    testing_want_equal(t, os_open(name, &f), NULL);
    testing_want_equal(t, read_all(t, &f, buf), so_str("bye"));
    testing_want_equal(t, os_file_close(&f), NULL);

    // Without create, a missing file is an error.
    testing_want_equal(t, os_remove(name), NULL);
    testing_want_equal(t, os_open_file(name, os_o_wronly, perm, &f), &os_err_not_exist);
}

static void test_seek(testing_t* t) {
    so_string name = tmp_name("seek");
    os_file f;
    if (!testing_want_equal(t, os_create(name, &f), NULL)) return;
    testing_want_equal(t, os_file_write_string(&f, so_str("0123456789"), NULL), NULL);

    int64_t abs = -1;
    testing_want_equal(t, os_file_seek(&f, 2, io_seek_start, &abs), NULL);
    testing_want_equal(t, abs, 2);
    testing_want_equal(t, os_file_seek(&f, 3, io_seek_current, &abs), NULL);
    testing_want_equal(t, abs, 5);
    so_byte abuf[2];
    so_bytes buf = so_make_slice(so_bytes, abuf);
    testing_want_equal(t, os_file_read(&f, buf, NULL), NULL);
    testing_want_equal(t, so_bytes_string(buf), so_str("56"));
    testing_want_equal(t, os_file_seek(&f, -1, io_seek_end, &abs), NULL);
    testing_want_equal(t, abs, 9);
    testing_want_equal(t, read_all(t, &f, buf), so_str("9"));

    // Writing past the end leaves a gap of zeros.
    testing_want_equal(t, os_file_seek(&f, 12, io_seek_start, NULL), NULL);
    testing_want_equal(t, os_file_write_string(&f, so_str("!"), NULL), NULL);
    testing_want_equal(t, os_file_seek(&f, 0, io_seek_end, &abs), NULL);
    testing_want_equal(t, abs, 13);

    testing_want_equal(t, os_file_seek(&f, -1, io_seek_start, &abs), &os_err_invalid);
    testing_want_equal(t, os_file_seek(&f, 0, 3, &abs), &os_err_invalid);
    testing_want_equal(t, os_file_close(&f), NULL);
    testing_want_equal(t, os_remove(name), NULL);
}

static void test_invalid_file(testing_t* t) {
    so_byte abuf[4];
    so_bytes buf = so_make_slice(so_bytes, abuf);
    so_int n = -1;
    int64_t abs = -1;

    // The zero file is not open.
    os_file f = {0};
    testing_want_equal(t, os_file_read(&f, buf, &n), &os_err_invalid);
    testing_want_equal(t, n, 0);
    testing_want_equal(t, os_file_write(&f, buf, &n), &os_err_invalid);
    testing_want_equal(t, os_file_seek(&f, 0, io_seek_start, &abs), &os_err_invalid);
    testing_want_equal(t, abs, 0);
    testing_want_equal(t, os_file_sync(&f), &os_err_invalid);
    testing_want_equal(t, os_file_close(&f), &os_err_invalid);

    // A closed file.
    so_string name = tmp_name("closed");
    if (!testing_want_equal(t, os_create(name, &f), NULL)) return;
    testing_want_equal(t, os_file_close(&f), NULL);
    testing_want_equal(t, os_file_read(&f, buf, &n), &os_err_closed);
    testing_want_equal(t, os_file_write(&f, buf, &n), &os_err_closed);
    testing_want_equal(t, os_file_seek(&f, 0, io_seek_start, &abs), &os_err_closed);
    testing_want_equal(t, os_file_sync(&f), &os_err_closed);
    testing_want_equal(t, os_file_close(&f), &os_err_closed);
    testing_want_equal(t, os_remove(name), NULL);
}

static void test_read_write_file(testing_t* t) {
    so_string name = tmp_name("whole");
    so_bytes data;

    // Empty, small, and larger than the initial buffer.
    static so_byte big[5000];
    for (size_t i = 0; i < sizeof(big); i++) big[i] = (so_byte)(i * 7);
    so_bytes inputs[] = {
        (so_bytes){0},
        so_string_bytes(so_str("hello\r\n\x1a\x00world\n")),  // no text-mode translation
        so_make_slice(so_bytes, big),
    };
    for (size_t i = 0; i < so_countof(inputs); i++) {
        if (!testing_want_equal(t, os_write_file(name, inputs[i], 0644), NULL)) continue;
        if (!testing_want_equal(t, os_read_file(&mem_system, name, &data), NULL)) continue;
        testing_want_equal(t, so_bytes_string(data), so_bytes_string(inputs[i]));
        mem_delete_slice(&mem_system, data);
    }
    testing_want_equal(t, os_remove(name), NULL);

    testing_want_equal(t, os_read_file(&mem_system, name, &data), &os_err_not_exist);
    testing_want_equal(t, data.len, 0);
    testing_want_equal(t, os_write_file(so_str("build/no_such_dir/file"), (so_bytes){0}, 0644), &os_err_not_exist);
}

static void test_reader_writer(testing_t* t) {
    so_string src_name = tmp_name("copy_src");
    so_string dst_name = tmp_name("copy_dst");
    testing_want_equal(t, os_write_file(src_name, so_string_bytes(so_str("copy me")), 0644), NULL);

    os_file src, dst;
    if (!testing_want_equal(t, os_open(src_name, &src), NULL)) return;
    if (!testing_want_equal(t, os_create(dst_name, &dst), NULL)) return;
    int64_t n = -1;
    testing_want_equal(t, io_copy(os_file_as_writer(&dst), os_file_as_reader(&src), &n), NULL);
    testing_want_equal(t, n, 7);
    testing_want_equal(t, os_file_close(&src), NULL);
    testing_want_equal(t, os_file_close(&dst), NULL);

    so_bytes data;
    testing_want_equal(t, os_read_file(&mem_system, dst_name, &data), NULL);
    testing_want_equal(t, so_bytes_string(data), so_str("copy me"));
    mem_delete_slice(&mem_system, data);
    testing_want_equal(t, os_remove(src_name), NULL);
    testing_want_equal(t, os_remove(dst_name), NULL);
}

static void test_std(testing_t* t) {
    // Empty writes don't show in the test output.
    os_file files[] = {os_stdout(), os_stderr()};
    for (size_t i = 0; i < so_countof(files); i++) {
        so_int n = -1;
        testing_want_equal(t, os_file_write_string(&files[i], so_str(""), &n), NULL);
        testing_want_equal(t, n, 0);
    }
    os_file in = os_stdin();
    testing_want_equal(t, os_file_read(&in, (so_bytes){0}, NULL), NULL);
}

static const testing_test tests[] = {
    {"create_read", test_create_read},
    {"open_errors", test_open_errors},
    {"open_file_flags", test_open_file_flags},
    {"seek", test_seek},
    {"invalid_file", test_invalid_file},
    {"read_write_file", test_read_write_file},
    {"reader_writer", test_reader_writer},
    {"std", test_std},
};

const testing_suite os_tests = {"os", tests, so_countof(tests)};

#endif  // __STDC_HOSTED__
