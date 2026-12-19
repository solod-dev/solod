#if __STDC_HOSTED__

#include "so/fmt/fmt.h"
#include "so/io/io.h"
#include "so/os/os.h"
#include "so/strconv/strconv.h"
#include "so/testing/testing.h"

#if !defined(_WIN32)
#include <unistd.h>  // symlink
#endif

// sandbox is a temporary directory for the files of one test.
typedef struct {
    so_byte dir_buf[os_max_path_len];
    so_string dir;
    so_byte names[3][os_max_path_len];  // slots for sandbox_path
} sandbox;

// sandbox_init creates the sandbox directory.
static bool sandbox_init(testing_t* t, sandbox* sb) {
    so_bytes buf = so_make_slice(so_bytes, sb->dir_buf);
    if (!testing_want_equal(t, os_mkdir_temp(buf, so_str(""), so_str("os_test_*"), &sb->dir), NULL)) return false;
    // Paths in the sandbox must never resolve outside of it.
    return testing_want_true(t, sb->dir.len > 1);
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

static void test_file_mode(testing_t* t) {
    testing_want_true(t, os_file_mode_is_regular(0644));
    testing_want_true(t, !os_file_mode_is_dir(0644));
    testing_want_true(t, os_file_mode_is_dir(os_mode_dir | 0755));
    testing_want_true(t, !os_file_mode_is_regular(os_mode_dir | 0755));
    testing_want_true(t, !os_file_mode_is_regular(os_mode_symlink | 0777));
    testing_want_true(t, !os_file_mode_is_regular(os_mode_irregular));
    // The special bits don't change the type.
    testing_want_true(t, os_file_mode_is_regular(os_mode_setuid | os_mode_setgid | os_mode_sticky | 0755));
    testing_want_equal(t, os_file_mode_perm(os_mode_dir | os_mode_sticky | 01777), (os_file_mode)0777);
}

static void test_stat(testing_t* t) {
    sandbox sb;
    if (!sandbox_init(t, &sb)) return;
    so_string file = sandbox_path(&sb, 0, "file.txt");
    so_string dir = sandbox_path(&sb, 1, "dir");
    time_time before = time_unix(time_time_unix(time_now()) - 2, 0);
    testing_want_equal(t, os_write_file(file, so_string_bytes(so_str("hello")), 0644), NULL);
    testing_want_equal(t, os_mkdir(dir, 0755), NULL);

    os_file_info fi;
    if (testing_want_equal(t, os_stat(file, &fi), NULL)) {
        testing_want_equal(t, fi.name, so_str("file.txt"));
        testing_want_true(t, fi.name.data == file.data + file.len - fi.name.len);
        testing_want_equal(t, fi.size, 5);
        testing_want_true(t, os_file_mode_is_regular(fi.mode));
#if defined(_WIN32)
        testing_want_equal(t, fi.mode, (os_file_mode)0666);
#else
        testing_want_equal(t, fi.mode, (os_file_mode)0644);  // the test umask is 022 or less
#endif
        testing_want_true(t, time_time_after(fi.mod_time, before));
        testing_want_true(t, time_since(fi.mod_time) < time_minute);
    }

    // A directory, with trailing separators.
    if (testing_want_equal(t, os_stat(sandbox_path(&sb, 2, "dir//"), &fi), NULL)) {
        testing_want_equal(t, fi.name, so_str("dir"));
        testing_want_true(t, os_file_mode_is_dir(fi.mode));
        testing_want_true(t, !os_file_mode_is_regular(fi.mode));
#if !defined(_WIN32)
        testing_want_equal(t, os_file_mode_perm(fi.mode), (os_file_mode)0755);
#endif
    }
    testing_want_equal(t, os_lstat(dir, &fi), NULL);
    testing_want_true(t, os_file_mode_is_dir(fi.mode));

    // A read-only file.
    so_string ro = sandbox_path(&sb, 2, "ro");
    testing_want_equal(t, os_write_file(ro, (so_bytes){0}, 0444), NULL);
    if (testing_want_equal(t, os_stat(ro, &fi), NULL)) {
        testing_want_equal(t, fi.mode, (os_file_mode)0444);
        testing_want_equal(t, fi.size, 0);
    }
    testing_want_equal(t, os_remove(ro), NULL);

    // Errors leave fi zero.
    fi.size = 1;
    testing_want_equal(t, os_stat(sandbox_path(&sb, 2, "missing"), &fi), &os_err_not_exist);
    testing_want_equal(t, fi.size, 0);
    testing_want_equal(t, fi.name.len, 0);
    testing_want_equal(t, os_lstat(sandbox_path(&sb, 2, "missing"), &fi), &os_err_not_exist);
#if !defined(_WIN32)
    testing_want_equal(t, os_stat(sandbox_path(&sb, 2, "file.txt/x"), &fi), &os_err_not_dir);
#endif
    so_byte nul[] = {'a', 0, 'b'};
    testing_want_equal(t, os_stat(so_bytes_string(so_make_slice(so_bytes, nul)), &fi), &os_err_invalid);

    testing_want_equal(t, os_remove(file), NULL);
    testing_want_equal(t, os_remove(dir), NULL);
    sandbox_free(t, &sb);
}

static void test_stat_name(testing_t* t) {
    // The name is the last element of the path, without trailing separators.
    struct {
        so_string path, name;
    } tests[] = {
        {so_str("."), so_str(".")},
        {so_str("./"), so_str(".")},
        {so_str("/"), so_str("/")},
#if !defined(_WIN32)
        {so_str("//"), so_str("/")},  // a UNC path prefix on Windows
#else
        {so_str("C:"), so_str(".")},
        {so_str("C:\\"), so_str("\\")},
        {so_str(".\\"), so_str(".")},
#endif
    };
    for (size_t i = 0; i < so_countof(tests); i++) {
        os_file_info fi;
        if (!testing_want_equal(t, os_stat(tests[i].path, &fi), NULL)) continue;
        testing_want_equal(t, fi.name, tests[i].name);
        testing_want_true(t, os_file_mode_is_dir(fi.mode));
    }
}

#if !defined(_WIN32)
static void test_symlink(testing_t* t) {
    sandbox sb;
    if (!sandbox_init(t, &sb)) return;
    so_string file = sandbox_path(&sb, 0, "file");
    so_string link = sandbox_path(&sb, 1, "link");
    testing_want_equal(t, os_write_file(file, so_string_bytes(so_str("data")), 0644), NULL);
    char clink[os_max_path_len + 1];
    memcpy(clink, link.data, (size_t)link.len);
    clink[link.len] = '\0';
    if (!testing_want_equal(t, symlink("file", clink), 0)) return;

    os_file_info lfi, sfi, ffi;
    testing_want_equal(t, os_lstat(link, &lfi), NULL);
    testing_want_equal(t, lfi.name, so_str("link"));
    testing_want_true(t, (lfi.mode & os_mode_type) == os_mode_symlink);
    testing_want_equal(t, os_stat(link, &sfi), NULL);
    testing_want_equal(t, sfi.name, so_str("link"));
    testing_want_true(t, os_file_mode_is_regular(sfi.mode));
    testing_want_equal(t, sfi.size, 4);
    testing_want_equal(t, os_stat(file, &ffi), NULL);
    testing_want_true(t, os_same_file(sfi, ffi));
    testing_want_true(t, !os_same_file(lfi, ffi));

    // A dangling link.
    testing_want_equal(t, os_remove(file), NULL);
    testing_want_equal(t, os_stat(link, &sfi), &os_err_not_exist);
    testing_want_equal(t, os_lstat(link, &lfi), NULL);
    // os_remove removes the link, not its target.
    testing_want_equal(t, os_write_file(file, (so_bytes){0}, 0644), NULL);
    testing_want_equal(t, os_remove(link), NULL);
    testing_want_equal(t, os_lstat(link, &lfi), &os_err_not_exist);
    testing_want_equal(t, os_stat(file, &ffi), NULL);
    testing_want_equal(t, os_remove(file), NULL);
    sandbox_free(t, &sb);
}
#endif

static void test_same_file(testing_t* t) {
    sandbox sb;
    if (!sandbox_init(t, &sb)) return;
    so_string a = sandbox_path(&sb, 0, "a");
    so_string b = sandbox_path(&sb, 1, "b");
    testing_want_equal(t, os_write_file(a, (so_bytes){0}, 0644), NULL);
    testing_want_equal(t, os_write_file(b, (so_bytes){0}, 0644), NULL);
    os_file_info fa, fa2, fb;
    testing_want_equal(t, os_stat(a, &fa), NULL);
    testing_want_equal(t, os_stat(sandbox_path(&sb, 2, "./a"), &fa2), NULL);
    testing_want_equal(t, os_stat(b, &fb), NULL);
    testing_want_true(t, os_same_file(fa, fa2));
    testing_want_true(t, !os_same_file(fa, fb));
    // Renaming keeps the file.
    testing_want_equal(t, os_rename(b, a), NULL);
    testing_want_equal(t, os_stat(a, &fa2), NULL);
    testing_want_true(t, os_same_file(fa2, fb));
    testing_want_equal(t, os_remove(a), NULL);
    sandbox_free(t, &sb);
}

static void test_rename_dir(testing_t* t) {
    sandbox sb;
    if (!sandbox_init(t, &sb)) return;
    so_string dir = sandbox_path(&sb, 0, "dir");
    so_string other = sandbox_path(&sb, 1, "other");
    so_string file = sandbox_path(&sb, 2, "file");
    testing_want_equal(t, os_mkdir(dir, 0755), NULL);
    testing_want_equal(t, os_mkdir(other, 0755), NULL);
    testing_want_equal(t, os_write_file(file, (so_bytes){0}, 0644), NULL);

    // A directory, even an empty one, is not replaced.
    testing_want_equal(t, os_rename(file, dir), &os_err_exist);
    testing_want_equal(t, os_rename(other, dir), &os_err_exist);
    testing_want_equal(t, os_rename(dir, dir), &os_err_exist);
    // The error for a missing old path comes first.
    testing_want_equal(t, os_rename(sandbox_path(&sb, 2, "missing"), dir), &os_err_not_exist);

    // A directory can be renamed.
    so_string moved = sandbox_path(&sb, 2, "moved");
    testing_want_equal(t, os_rename(other, moved), NULL);
    os_file_info fi;
    testing_want_equal(t, os_stat(moved, &fi), NULL);
    testing_want_true(t, os_file_mode_is_dir(fi.mode));
    testing_want_equal(t, os_stat(other, &fi), &os_err_not_exist);

    testing_want_equal(t, os_remove(moved), NULL);
    testing_want_equal(t, os_remove(dir), NULL);
    testing_want_equal(t, os_remove(sandbox_path(&sb, 2, "file")), NULL);
    sandbox_free(t, &sb);
}

// dir_want is an entry a test expects to read from a directory.
typedef struct {
    so_string name;
    os_file_mode type;
    so_int seen;
} dir_want;

// check_dir reads the directory and checks that it has exactly the wanted
// entries, in any order.
static void check_dir(testing_t* t, so_string name, dir_want* want, size_t nwant) {
    os_dir d;
    if (!testing_want_equal(t, os_open_dir(name, &d), NULL)) return;
    os_dir_entry e;
    while (os_dir_next(&d, &e)) {
        size_t i = 0;
        while (i < nwant && !so_string_eq(want[i].name, e.name)) i++;
        if (i == nwant) {
            // An unexpected entry: show its name.
            testing_want_equal(t, e.name, so_str(""));
            continue;
        }
        want[i].seen++;
        testing_want_equal(t, e.type, want[i].type);
    }
    testing_want_equal(t, os_dir_err(&d), NULL);
    // The end is sticky.
    testing_want_true(t, !os_dir_next(&d, &e));
    testing_want_equal(t, e.name.len, 0);
    testing_want_equal(t, os_dir_close(&d), NULL);
    for (size_t i = 0; i < nwant; i++) {
        testing_row(t, (so_int)i);
        testing_want_equal(t, want[i].seen, 1);
    }
}

static void test_read_dir(testing_t* t) {
    sandbox sb;
    if (!sandbox_init(t, &sb)) return;
    // An empty directory.
    check_dir(t, sb.dir, NULL, 0);

    testing_want_equal(t, os_write_file(sandbox_path(&sb, 0, "file.txt"), (so_bytes){0}, 0644), NULL);
    testing_want_equal(t, os_write_file(sandbox_path(&sb, 0, ".hidden"), (so_bytes){0}, 0644), NULL);
    testing_want_equal(t, os_write_file(sandbox_path(&sb, 0, "привет"), (so_bytes){0}, 0644), NULL);
    testing_want_equal(t, os_mkdir(sandbox_path(&sb, 0, "sub"), 0755), NULL);
    testing_want_equal(t, os_write_file(sandbox_path(&sb, 0, "sub/inner"), (so_bytes){0}, 0644), NULL);
    // A long name: 100 two-byte runes.
    so_byte long_buf[200];
    for (size_t i = 0; i < so_countof(long_buf); i += 2) {
        long_buf[i] = 0xd0;
        long_buf[i + 1] = 0xb6;  // ж
    }
    so_string long_name = so_bytes_string(so_make_slice(so_bytes, long_buf));
    so_byte long_path_buf[os_max_path_len];
    so_string long_path =
        fmt_sprintf(so_make_slice(so_bytes, long_path_buf), "%s/%s", fmt_str(sb.dir), fmt_str(long_name));
    testing_want_equal(t, os_write_file(long_path, (so_bytes){0}, 0644), NULL);
#if !defined(_WIN32)
    char clink[os_max_path_len + 1];
    so_string link = sandbox_path(&sb, 1, "link");
    memcpy(clink, link.data, (size_t)link.len);
    clink[link.len] = '\0';
    testing_want_equal(t, symlink("sub", clink), 0);
#endif

    dir_want want[] = {
        {so_str("file.txt"), 0, 0},
        {so_str(".hidden"), 0, 0},
        {so_str("привет"), 0, 0},
        {so_str("sub"), os_mode_dir, 0},
        {long_name, 0, 0},
#if !defined(_WIN32)
        {so_str("link"), os_mode_symlink, 0},
#endif
    };
    check_dir(t, sb.dir, want, so_countof(want));
    // Trailing separators are fine.
    dir_want want_sub[] = {{so_str("inner"), 0, 0}};
    check_dir(t, sandbox_path(&sb, 2, "sub/"), want_sub, so_countof(want_sub));

#if !defined(_WIN32)
    testing_want_equal(t, os_remove(link), NULL);
#endif
    testing_want_equal(t, os_remove(long_path), NULL);
    testing_want_equal(t, os_remove(sandbox_path(&sb, 0, "sub/inner")), NULL);
    testing_want_equal(t, os_remove(sandbox_path(&sb, 0, "sub")), NULL);
    testing_want_equal(t, os_remove(sandbox_path(&sb, 0, "привет")), NULL);
    testing_want_equal(t, os_remove(sandbox_path(&sb, 0, ".hidden")), NULL);
    testing_want_equal(t, os_remove(sandbox_path(&sb, 0, "file.txt")), NULL);
    sandbox_free(t, &sb);
}

static void test_read_dir_many(testing_t* t) {
    // More entries than one system call returns.
    enum { n = 300 };
    sandbox sb;
    if (!sandbox_init(t, &sb)) return;
    for (int i = 0; i < n; i++) {
        so_byte name[16];
        so_string s = fmt_sprintf(so_make_slice(so_bytes, name), "f%03d", fmt_int(i));
        so_byte path[os_max_path_len];
        so_string p = fmt_sprintf(so_make_slice(so_bytes, path), "%s/%s", fmt_str(sb.dir), fmt_str(s));
        testing_want_equal(t, os_write_file(p, (so_bytes){0}, 0644), NULL);
    }
    bool seen[n] = {0};
    so_int count = 0;
    os_dir d;
    testing_want_equal(t, os_open_dir(sb.dir, &d), NULL);
    os_dir_entry e;
    while (os_dir_next(&d, &e)) {
        count++;
        so_int i = 0;
        so_error* err = strconv_atoi(so_string_slice(e.name, 1, e.name.len), &i);
        if (testing_want_equal(t, err, NULL) && testing_want_true(t, 0 <= i && i < n)) {
            testing_want_true(t, !seen[i]);
            seen[i] = true;
        }
    }
    testing_want_equal(t, os_dir_err(&d), NULL);
    testing_want_equal(t, os_dir_close(&d), NULL);
    testing_want_equal(t, count, n);

    for (int i = 0; i < n; i++) {
        so_byte path[os_max_path_len];
        so_string p = fmt_sprintf(so_make_slice(so_bytes, path), "%s/f%03d", fmt_str(sb.dir), fmt_int(i));
        testing_want_equal(t, os_remove(p), NULL);
    }
    sandbox_free(t, &sb);
}

static void test_read_dir_errors(testing_t* t) {
    sandbox sb;
    if (!sandbox_init(t, &sb)) return;
    so_string file = sandbox_path(&sb, 0, "file");
    testing_want_equal(t, os_write_file(file, (so_bytes){0}, 0644), NULL);

    os_dir d;
    d.open = true;  // os_open_dir clears d on errors
    testing_want_equal(t, os_open_dir(sandbox_path(&sb, 1, "missing"), &d), &os_err_not_exist);
    testing_want_true(t, !d.open);
    testing_want_equal(t, os_open_dir(file, &d), &os_err_not_dir);
    testing_want_equal(t, os_open_dir(so_str(""), &d), &os_err_not_exist);
    so_byte nul[] = {'a', 0, 'b'};
    testing_want_equal(t, os_open_dir(so_bytes_string(so_make_slice(so_bytes, nul)), &d), &os_err_invalid);

    // The zero os_dir is not open.
    os_dir_entry e;
    os_dir zero = {0};
    testing_want_true(t, !os_dir_next(&zero, &e));
    testing_want_equal(t, os_dir_err(&zero), &os_err_invalid);
    testing_want_equal(t, os_dir_close(&zero), &os_err_invalid);

    // A closed os_dir.
    testing_want_equal(t, os_open_dir(sb.dir, &d), NULL);
    testing_want_equal(t, os_dir_close(&d), NULL);
    testing_want_true(t, !os_dir_next(&d, &e));
    testing_want_equal(t, os_dir_err(&d), &os_err_closed);
    testing_want_equal(t, os_dir_close(&d), &os_err_closed);

    testing_want_equal(t, os_remove(file), NULL);
    sandbox_free(t, &sb);
}

static void test_env(testing_t* t) {
    so_string key = so_str("SO_OS_TEST_ENV");
    so_byte buf[64];
    so_bytes b = so_make_slice(so_bytes, buf);
    so_string value;
    testing_want_equal(t, os_unsetenv(key), NULL);
    testing_want_equal(t, os_lookup_env(b, key, &value), &os_err_not_exist);
    testing_want_equal(t, os_getenv(b, key), so_str(""));

    testing_want_equal(t, os_setenv(key, so_str("привет, world")), NULL);
    testing_want_equal(t, os_lookup_env(b, key, &value), NULL);
    testing_want_equal(t, value, so_str("привет, world"));
    testing_want_true(t, value.data == buf);
    testing_want_equal(t, os_getenv(b, key), so_str("привет, world"));
    // Setting again replaces the value.
    testing_want_equal(t, os_setenv(key, so_str("x=1")), NULL);
    testing_want_equal(t, os_getenv(b, key), so_str("x=1"));

    // An empty value is set, unlike a missing one.
    testing_want_equal(t, os_setenv(key, so_str("")), NULL);
    value.len = 1;
    testing_want_equal(t, os_lookup_env(b, key, &value), NULL);
    testing_want_equal(t, value.len, 0);

    // A value that doesn't fit.
    testing_want_equal(t, os_setenv(key, so_str("hello")), NULL);
    testing_want_equal(t, os_lookup_env((so_bytes){buf, 4, so_countof(buf)}, key, &value), &io_err_short_buffer);
    testing_want_equal(t, value.len, 0);
    testing_want_equal(t, os_getenv((so_bytes){buf, 4, so_countof(buf)}, key), so_str(""));
    testing_want_equal(t, os_getenv((so_bytes){buf, 5, so_countof(buf)}, key), so_str("hello"));

    testing_want_equal(t, os_unsetenv(key), NULL);
    testing_want_equal(t, os_lookup_env(b, key, &value), &os_err_not_exist);
    // Unsetting a missing variable is fine.
    testing_want_equal(t, os_unsetenv(key), NULL);
}

static void test_env_long(testing_t* t) {
    // Longer than a path, and the longest value allowed.
    so_string key = so_str("SO_OS_TEST_ENV_LONG");
    static so_byte long_buf[os_max_env_len + 1];
    static so_byte buf[os_max_env_len];
    memset(long_buf, 'v', sizeof(long_buf));
    so_int lens[] = {5000, os_max_env_len};
    for (size_t i = 0; i < so_countof(lens); i++) {
        testing_row(t, (so_int)i);
        so_string long_value = {long_buf, lens[i]};
        testing_want_equal(t, os_setenv(key, long_value), NULL);
        so_string got = os_getenv(so_make_slice(so_bytes, buf), key);
        // Compare the lengths first: a long value makes a long message.
        if (testing_want_equal(t, got.len, long_value.len)) testing_want_true(t, so_string_eq(got, long_value));
    }
    testing_row(t, -1);
    so_string too_long = {long_buf, os_max_env_len + 1};
    testing_want_equal(t, os_setenv(key, too_long), &os_err_invalid);
    testing_want_equal(t, os_unsetenv(key), NULL);
}

static void test_env_invalid(testing_t* t) {
    so_byte buf[16];
    so_string value;
    so_byte nul[] = {'a', 0, 'b'};
    so_string with_nul = so_bytes_string(so_make_slice(so_bytes, nul));
    so_string keys[] = {so_str(""), so_str("A=B"), so_str("=A"), with_nul};
    for (size_t i = 0; i < so_countof(keys); i++) {
        testing_row(t, (so_int)i);
        testing_want_equal(t, os_setenv(keys[i], so_str("x")), &os_err_invalid);
        testing_want_equal(t, os_unsetenv(keys[i]), &os_err_invalid);
        testing_want_equal(t, os_lookup_env(so_make_slice(so_bytes, buf), keys[i], &value), &os_err_not_exist);
    }
    testing_row(t, -1);
    testing_want_equal(t, os_setenv(so_str("SO_OS_TEST_ENV"), with_nul), &os_err_invalid);
}

static void test_getpid(testing_t* t) {
    int pid = os_getpid();
    testing_want_true(t, pid > 0);
    testing_want_equal(t, os_getpid(), pid);
}

static void test_getwd(testing_t* t) {
    so_byte buf[os_max_path_len];
    so_string dir;
    if (!testing_want_equal(t, os_getwd(so_make_slice(so_bytes, buf), &dir), NULL)) return;
#if defined(_WIN32)
    testing_want_true(t, dir.len >= 3 && dir.data[1] == ':' && dir.data[2] == '\\');
#else
    testing_want_true(t, dir.len >= 1 && dir.data[0] == '/');
#endif
    // It is the same directory as ".".
    os_file_info wd, dot;
    testing_want_equal(t, os_stat(dir, &wd), NULL);
    testing_want_equal(t, os_stat(so_str("."), &dot), NULL);
    testing_want_true(t, os_file_mode_is_dir(wd.mode));
    testing_want_true(t, os_same_file(wd, dot));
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

static void test_args(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    char prog[] = "prog", empty[] = "", arg[] = "-v=1";
    char* argv[] = {prog, empty, arg, NULL};
    so_strings args = os_args(a, 3, argv);
    if (!testing_want_equal(t, args.len, 3)) return;
    testing_want_equal(t, args.data[0], so_str("prog"));
    testing_want_equal(t, args.data[1], so_str(""));
    testing_want_equal(t, args.data[2], so_str("-v=1"));
    testing_want_true(t, args.data[2].data == (so_byte*)arg);  // a view of argv
    mem_delete_slice(a, args);

    // No arguments give an empty slice.
    args = os_args(a, 0, argv);
    testing_want_equal(t, args.len, 0);
    mem_delete_slice(a, args);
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
    {"file_mode", test_file_mode},
    {"stat", test_stat},
    {"stat_name", test_stat_name},
#if !defined(_WIN32)
    {"symlink", test_symlink},
#endif
    {"same_file", test_same_file},
    {"rename_dir", test_rename_dir},
    {"read_dir", test_read_dir},
    {"read_dir_many", test_read_dir_many},
    {"read_dir_errors", test_read_dir_errors},
    {"env", test_env},
    {"env_long", test_env_long},
    {"env_invalid", test_env_invalid},
    {"args", test_args},
    {"getpid", test_getpid},
    {"getwd", test_getwd},
    {"std", test_std},
};

const testing_suite os_tests = {"os", tests, so_countof(tests)};

#endif  // __STDC_HOSTED__
