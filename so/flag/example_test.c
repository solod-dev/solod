#include "so/bytes/bytes.h"
#include "so/flag/flag.h"
#include "so/testing/testing.h"

static void example_parse(testing_t* t) {
    // A program would pass the arguments from os_args, without the first.
    so_string args[] = {so_str("-n"), so_str("3"), so_str("-v"), so_str("--name=gopher"), so_str("file.txt")};

    flag_set fs = flag_new_set(so_str("app"));
    so_int n;
    bool verbose;
    so_string name;
    flag_set_int(&fs, &n, so_str("n"), 1, so_str("number of items"));
    flag_set_bool(&fs, &verbose, so_str("v"), false, so_str("verbose output"));
    flag_set_string(&fs, &name, so_str("name"), so_str("world"), so_str("who to greet"));

    so_error* err = flag_set_parse(&fs, so_make_slice(so_strings, args));
    testing_want_equal(t, err, NULL);
    testing_want_equal(t, n, 3);
    testing_want_true(t, verbose);
    testing_want_equal(t, name, so_str("gopher"));
    testing_want_equal(t, flag_set_args(&fs).len, 1);
    testing_want_equal(t, flag_set_arg(&fs, 0), so_str("file.txt"));
}

static void example_usage(testing_t* t) {
    so_byte buf[256];
    bytes_buffer out = bytes_fixed_buffer((so_bytes){buf, 0, so_countof(buf)});
    flag_set fs = flag_new_set_output(so_str("app"), bytes_buffer_as_writer(&out));
    so_string dir;
    bool verbose;
    flag_set_string(&fs, &dir, so_str("dir"), so_str("."), so_str("search `path` for files"));
    flag_set_bool(&fs, &verbose, so_str("v"), false, so_str("verbose output"));

    // -h prints the usage message, unless the program defines it.
    so_string args[] = {so_str("-h")};
    so_error* err = flag_set_parse(&fs, so_make_slice(so_strings, args));
    testing_want_equal(t, err, &flag_err_help);
    testing_want_equal(t, bytes_buffer_string(&out),
                       so_str("Usage of app:\n"
                              "  -dir path\n"
                              "    \tsearch path for files\n"
                              "  -v\tverbose output\n"));
}

static void example_error(testing_t* t) {
    so_byte buf[256];
    bytes_buffer out = bytes_fixed_buffer((so_bytes){buf, 0, so_countof(buf)});
    flag_set fs = flag_new_set_output(so_str("app"), bytes_buffer_as_writer(&out));
    so_int n;
    flag_set_int(&fs, &n, so_str("n"), 1, so_str("number of items"));

    // A failed parse prints the error and the usage message.
    so_string args[] = {so_str("-n"), so_str("many")};
    so_error* err = flag_set_parse(&fs, so_make_slice(so_strings, args));
    testing_want_equal(t, err, &flag_err_parse);
    testing_want_equal(t, bytes_buffer_string(&out),
                       so_str("invalid value \"many\" for flag -n: parse error\n"
                              "Usage of app:\n"
                              "  -n int\n"
                              "    \tnumber of items\n"));
}

static const testing_test tests[] = {
    {"parse", example_parse},
    {"usage", example_usage},
    {"error", example_error},
};

const testing_suite flag_examples = {"flag_examples", tests, so_countof(tests)};
