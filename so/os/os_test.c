#if __STDC_HOSTED__

#include "so/fmt/fmt.h"
#include "so/io/io.h"
#include "so/os/os.h"
#include "so/testing/testing.h"

// sandbox is a temporary directory for the files of one test.
typedef struct {
    so_byte dir_buf[os_max_path_len];
    so_string dir;
    so_byte names[2][os_max_path_len];  // slots for sandbox_path
} sandbox;

// sandbox_init creates the sandbox directory.
static bool sandbox_init(testing_t* t, sandbox* sb) {
    so_bytes buf = so_make_slice(so_bytes, sb->dir_buf);
    return testing_want_equal(t, os_mkdir_temp(buf, so_str(""), so_str("os_test_*"), &sb->dir), NULL);
}

// sandbox_path returns the path of the named file in the sandbox. The
// path stays valid until the next call with the same slot.
static so_string sandbox_path(sandbox* sb, int slot, const char* name) {
    so_bytes buf = so_make_slice(so_bytes, sb->names[slot]);
    return fmt_sprintf(buf, "%s/%s", fmt_str(sb->dir), fmt_str(so_make_string(name)));
}

// sandbox_free removes the sandbox directory, which must be empty.
static void sandbox_free(testing_t* t, sandbox* sb) {
    testing_want_equal(t, os_remove(sb->dir), NULL);
}

// read_all reads f to the end into buf and returns the data.
static so_string read_all(testing_t* t, os_file* f, so_bytes buf) {
    so_int n = 0;
    so_error* err = io_read_full(os_file_as_reader(f), buf, &n);
    if (err != &io_eof && err != &io_err_unexpected_eof) testing_want_equal(t, err, &io_eof);
    return so_bytes_string(so_slice(buf, 0, n));
}

static void test_create_read(testing_t* t) {
    sandbox sb;
    if (!sandbox_init(t, &sb)) return;
    so_string name = sandbox_path(&sb, 0, "create_read");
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
    sandbox_free(t, &sb);
}

static void test_open_errors(testing_t* t) {
    sandbox sb;
    if (!sandbox_init(t, &sb)) return;
    os_file f = {.open = true};
    so_string missing = sandbox_path(&sb, 1, "missing");
    testing_want_equal(t, os_open(missing, &f), &os_err_not_exist);
    testing_want_true(t, !f.open);
    testing_want_equal(t, os_open(sandbox_path(&sb, 0, "no_such_dir/file"), &f), &os_err_not_exist);
    testing_want_equal(t, os_remove(missing), &os_err_not_exist);

    // Exclusive create of an existing file.
    so_string name = sandbox_path(&sb, 0, "excl");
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
    sandbox_free(t, &sb);
}

static void test_open_file_flags(testing_t* t) {
    sandbox sb;
    if (!sandbox_init(t, &sb)) return;
    so_string name = sandbox_path(&sb, 0, "flags");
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
    sandbox_free(t, &sb);
}

static void test_seek(testing_t* t) {
    sandbox sb;
    if (!sandbox_init(t, &sb)) return;
    so_string name = sandbox_path(&sb, 0, "seek");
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
    sandbox_free(t, &sb);
}

static void test_invalid_file(testing_t* t) {
    sandbox sb;
    if (!sandbox_init(t, &sb)) return;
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
    so_string name = sandbox_path(&sb, 0, "closed");
    if (!testing_want_equal(t, os_create(name, &f), NULL)) return;
    testing_want_equal(t, os_file_close(&f), NULL);
    testing_want_equal(t, os_file_read(&f, buf, &n), &os_err_closed);
    testing_want_equal(t, os_file_write(&f, buf, &n), &os_err_closed);
    testing_want_equal(t, os_file_seek(&f, 0, io_seek_start, &abs), &os_err_closed);
    testing_want_equal(t, os_file_sync(&f), &os_err_closed);
    testing_want_equal(t, os_file_close(&f), &os_err_closed);
    testing_want_equal(t, os_remove(name), NULL);
    sandbox_free(t, &sb);
}

static void test_read_write_file(testing_t* t) {
    sandbox sb;
    if (!sandbox_init(t, &sb)) return;
    so_string name = sandbox_path(&sb, 0, "whole");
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
    testing_want_equal(t, os_write_file(sandbox_path(&sb, 0, "no_such_dir/file"), (so_bytes){0}, 0644), &os_err_not_exist);
    sandbox_free(t, &sb);
}

static void test_reader_writer(testing_t* t) {
    sandbox sb;
    if (!sandbox_init(t, &sb)) return;
    so_string src_name = sandbox_path(&sb, 0, "copy_src");
    so_string dst_name = sandbox_path(&sb, 1, "copy_dst");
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
    sandbox_free(t, &sb);
}

static void test_mkdir(testing_t* t) {
    sandbox sb;
    if (!sandbox_init(t, &sb)) return;
    so_string dir = sandbox_path(&sb, 0, "dir");
    testing_want_equal(t, os_mkdir(dir, 0755), NULL);
    testing_want_equal(t, os_mkdir(dir, 0755), &os_err_exist);
    testing_want_equal(t, os_mkdir(sandbox_path(&sb, 1, "missing/dir"), 0755), &os_err_not_exist);

    // A directory with a file in it can't be removed.
    so_string file = sandbox_path(&sb, 1, "dir/file");
    testing_want_equal(t, os_write_file(file, so_string_bytes(so_str("x")), 0644), NULL);
    testing_want_equal(t, os_remove(dir), &os_err_exist);
    testing_want_equal(t, os_remove(file), NULL);
    testing_want_equal(t, os_remove(dir), NULL);
    testing_want_equal(t, os_remove(dir), &os_err_not_exist);

    so_byte nul[] = {'a', 0, 'b'};
    testing_want_equal(t, os_mkdir(so_bytes_string(so_make_slice(so_bytes, nul)), 0755), &os_err_invalid);
    sandbox_free(t, &sb);
}

static void test_rename(testing_t* t) {
    sandbox sb;
    if (!sandbox_init(t, &sb)) return;
    so_string from = sandbox_path(&sb, 0, "from");
    so_string to = sandbox_path(&sb, 1, "to");
    so_bytes data;

    testing_want_equal(t, os_write_file(from, so_string_bytes(so_str("one")), 0644), NULL);
    testing_want_equal(t, os_rename(from, to), NULL);
    testing_want_equal(t, os_read_file(&mem_system, from, &data), &os_err_not_exist);
    if (testing_want_equal(t, os_read_file(&mem_system, to, &data), NULL)) {
        testing_want_equal(t, so_bytes_string(data), so_str("one"));
        mem_delete_slice(&mem_system, data);
    }

    // An existing file is replaced.
    testing_want_equal(t, os_write_file(from, so_string_bytes(so_str("two")), 0644), NULL);
    testing_want_equal(t, os_rename(from, to), NULL);
    if (testing_want_equal(t, os_read_file(&mem_system, to, &data), NULL)) {
        testing_want_equal(t, so_bytes_string(data), so_str("two"));
        mem_delete_slice(&mem_system, data);
    }

    testing_want_equal(t, os_rename(from, to), &os_err_not_exist);
    so_byte nul[] = {'a', 0, 'b'};
    testing_want_equal(t, os_rename(to, so_bytes_string(so_make_slice(so_bytes, nul))), &os_err_invalid);
    testing_want_equal(t, os_remove(to), NULL);
    sandbox_free(t, &sb);
}

static void test_temp_dir(testing_t* t) {
    so_byte abuf[os_max_path_len];
    so_string dir = os_temp_dir(so_make_slice(so_bytes, abuf));
    testing_want_true(t, dir.len > 0);
    testing_want_true(t, dir.data == abuf);
    // Usable as a directory for new files.
    so_byte nbuf[os_max_path_len];
    so_string name;
    os_file f;
    if (testing_want_equal(t, os_create_temp(so_make_slice(so_bytes, nbuf), dir, so_str(""), &f, &name), NULL)) {
        testing_want_equal(t, os_file_close(&f), NULL);
        testing_want_equal(t, os_remove(name), NULL);
    }
    testing_want_panic(t, os_temp_dir((so_bytes){abuf, os_max_path_len - 1, os_max_path_len}));
}

// has_affixes reports whether the base name of path is prefix + digits +
// suffix, with at least one digit.
static bool has_affixes(so_string path, so_string dir, const char* prefix, const char* suffix) {
    so_string p = so_make_string(prefix), s = so_make_string(suffix);
    so_int base = dir.len + 1;
    if (path.len < base + p.len + 1 + s.len) return false;
    if (memcmp(path.data, dir.data, (size_t)dir.len) != 0) return false;
    if (memcmp(path.data + base, p.data, (size_t)p.len) != 0) return false;
    if (memcmp(path.data + path.len - s.len, s.data, (size_t)s.len) != 0) return false;
    for (so_int i = base + p.len; i < path.len - s.len; i++) {
        if (path.data[i] < '0' || path.data[i] > '9') return false;
    }
    return true;
}

static void test_create_temp(testing_t* t) {
    sandbox sb;
    if (!sandbox_init(t, &sb)) return;
    so_byte abuf[2][os_max_path_len];
    so_bytes buf0 = so_make_slice(so_bytes, abuf[0]), buf1 = so_make_slice(so_bytes, abuf[1]);
    so_string name0, name1;
    os_file f0, f1;

    // The random part replaces the last '*' ('*' is not a valid file name
    // character on Windows, so there is only one here).
    if (!testing_want_equal(t, os_create_temp(buf0, sb.dir, so_str("a*.txt"), &f0, &name0), NULL)) return;
    testing_want_true(t, name0.data == abuf[0]);
    testing_want_true(t, has_affixes(name0, sb.dir, "a", ".txt"));
    // Without '*', it goes at the end. Names differ.
    if (!testing_want_equal(t, os_create_temp(buf1, sb.dir, so_str("a.txt"), &f1, &name1), NULL)) return;
    testing_want_true(t, has_affixes(name1, sb.dir, "a.txt", ""));
    testing_want_true(t, !so_string_eq(name0, name1));

    // The file is open for reading and writing.
    so_byte rbuf[8];
    testing_want_equal(t, os_file_write_string(&f0, so_str("temp"), NULL), NULL);
    testing_want_equal(t, os_file_seek(&f0, 0, io_seek_start, NULL), NULL);
    so_int n = 0;
    testing_want_equal(t, os_file_read(&f0, so_make_slice(so_bytes, rbuf), &n), NULL);
    testing_want_equal(t, so_bytes_string((so_bytes){rbuf, n, n}), so_str("temp"));
    testing_want_equal(t, os_file_close(&f0), NULL);
    testing_want_equal(t, os_file_close(&f1), NULL);
    testing_want_equal(t, os_remove(name0), NULL);
    testing_want_equal(t, os_remove(name1), NULL);

    // A trailing separator in dir is kept as is.
    so_string dir_slash = sandbox_path(&sb, 0, "");
    if (testing_want_equal(t, os_create_temp(buf0, dir_slash, so_str("x"), &f0, &name0), NULL)) {
        testing_want_true(t, has_affixes(name0, sb.dir, "x", ""));
        testing_want_equal(t, os_file_close(&f0), NULL);
        testing_want_equal(t, os_remove(name0), NULL);
    }

    // dir may be a view into buf.
    so_string dir = os_temp_dir(buf0);
    if (testing_want_equal(t, os_create_temp(buf0, dir, so_str("os_test_*"), &f0, &name0), NULL)) {
        testing_want_equal(t, os_file_close(&f0), NULL);
        testing_want_equal(t, os_remove(name0), NULL);
    }

    // Errors.
    testing_want_equal(t, os_create_temp(buf0, sb.dir, so_str("a/b*"), &f0, &name0), &os_err_invalid);
    testing_want_true(t, !f0.open);
    testing_want_equal(t, name0.len, 0);
    testing_want_equal(t, os_create_temp(buf0, sandbox_path(&sb, 1, "missing"), so_str(""), &f0, &name0),
                       &os_err_not_exist);
    so_byte small[8];
    testing_want_equal(t, os_create_temp(so_make_slice(so_bytes, small), sb.dir, so_str(""), &f0, &name0),
                       &os_err_invalid);
    sandbox_free(t, &sb);
}

static void test_mkdir_temp(testing_t* t) {
    sandbox sb;
    if (!sandbox_init(t, &sb)) return;
    so_byte abuf[os_max_path_len];
    so_string name;
    if (testing_want_equal(t, os_mkdir_temp(so_make_slice(so_bytes, abuf), sb.dir, so_str("d*.tmp"), &name), NULL)) {
        testing_want_true(t, has_affixes(name, sb.dir, "d", ".tmp"));
        // It is a directory: a file can be created in it.
        so_byte nbuf[os_max_path_len];
        so_string file = fmt_sprintf(so_make_slice(so_bytes, nbuf), "%s/f", fmt_str(name));
        testing_want_equal(t, os_write_file(file, (so_bytes){0}, 0644), NULL);
        testing_want_equal(t, os_remove(file), NULL);
        testing_want_equal(t, os_remove(name), NULL);
    }
    testing_want_equal(t, os_mkdir_temp(so_make_slice(so_bytes, abuf), sb.dir, so_str("a/b"), &name), &os_err_invalid);
    sandbox_free(t, &sb);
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
    {"mkdir", test_mkdir},
    {"rename", test_rename},
    {"temp_dir", test_temp_dir},
    {"create_temp", test_create_temp},
    {"mkdir_temp", test_mkdir_temp},
    {"std", test_std},
};

const testing_suite os_tests = {"os", tests, so_countof(tests)};

#endif  // __STDC_HOSTED__
