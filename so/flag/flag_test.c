#include "so/bytes/bytes.h"
#include "so/flag/flag.h"
#include "so/testing/testing.h"

// --- Parsing, compared with Go (see gen/flag) ---

typedef struct {
    so_string args[16];
    so_int nargs;
    so_error* err;
    bool b, boolv;
    so_int i;
    int64_t i64;
    so_uint u;
    uint64_t u64;
    so_string s;
    uint64_t f64;
    so_string x;
    so_string rest[8];
    so_int nrest;
    so_string out;
} parse_case;
static const parse_case parse_cases[] = {
#include "so/flag/testdata/parse.inc"
};

// vars are the variables of the flags of test_set.
typedef struct {
    bool b, boolv;
    so_int i;
    int64_t i64;
    so_uint u;
    uint64_t u64;
    so_string s;
    double f64;
    so_string x;
} vars;

// test_set defines the flags of gen/flag, writing its output to out.
static flag_set test_set(vars* v, bytes_buffer* out) {
    flag_set fs = flag_new_set_output(so_str("test"), bytes_buffer_as_writer(out));
    flag_set_bool(&fs, &v->b, so_str("b"), false, so_str("a one-letter bool"));
    flag_set_bool(&fs, &v->boolv, so_str("bool"), false, so_str("bool value"));
    flag_set_int(&fs, &v->i, so_str("int"), 0, so_str("int value"));
    flag_set_int64(&fs, &v->i64, so_str("int64"), 0, so_str("int64 value with a `count`"));
    flag_set_uint(&fs, &v->u, so_str("uint"), 0, so_str("uint value"));
    flag_set_uint64(&fs, &v->u64, so_str("uint64"), 0, so_str("uint64 value\non two lines"));
    flag_set_string(&fs, &v->s, so_str("string"), so_str(""), so_str("string value"));
    flag_set_float64(&fs, &v->f64, so_str("float64"), 0, so_str("float64 value"));
    flag_set_string(&fs, &v->x, so_str("x"), so_str(""), so_str("a one-letter `string`, with `two` quoted words"));
    return fs;
}

static void test_parse(testing_t* t) {
    so_byte buf[2048];
    for (so_int i = 0; i < so_countof(parse_cases); i++) {
        testing_row(t, i);
        const parse_case* c = &parse_cases[i];
        vars v;
        bytes_buffer out = bytes_fixed_buffer((so_bytes){buf, 0, so_countof(buf)});
        flag_set fs = test_set(&v, &out);
        so_error* err = flag_set_parse(&fs, (so_strings){(so_string*)c->args, c->nargs, c->nargs});
        testing_want_equal(t, err, c->err);
        testing_want_equal(t, v.b, c->b);
        testing_want_equal(t, v.boolv, c->boolv);
        testing_want_equal(t, v.i, c->i);
        testing_want_equal(t, v.i64, c->i64);
        testing_want_equal(t, v.u, c->u);
        testing_want_equal(t, v.u64, c->u64);
        testing_want_equal(t, v.s, c->s);
        uint64_t bits;
        memcpy(&bits, &v.f64, sizeof(bits));
        testing_want_equal(t, bits, c->f64);
        testing_want_equal(t, v.x, c->x);
        so_strings rest = flag_set_args(&fs);
        if (testing_want_equal(t, rest.len, c->nrest)) {
            for (so_int j = 0; j < rest.len; j++) testing_want_equal(t, rest.data[j], c->rest[j]);
        }
        testing_want_equal(t, bytes_buffer_string(&out), c->out);
    }
}

// --- Other tests ---

static void test_args(testing_t* t) {
    flag_set fs = {0};
    bool b;
    flag_set_bool(&fs, &b, so_str("b"), false, so_str(""));
    // Before parsing, there are no arguments.
    testing_want_equal(t, flag_set_args(&fs).len, 0);
    testing_want_equal(t, flag_set_arg(&fs, 0), so_str(""));

    so_string args[] = {so_str("-b"), so_str("one"), so_str("two")};
    testing_want_equal(t, flag_set_parse(&fs, so_make_slice(so_strings, args)), NULL);
    so_strings rest = flag_set_args(&fs);
    testing_want_equal(t, rest.len, 2);
    testing_want_true(t, rest.data == args + 1);  // a view of args
    testing_want_equal(t, flag_set_arg(&fs, 0), so_str("one"));
    testing_want_equal(t, flag_set_arg(&fs, 1), so_str("two"));
    testing_want_equal(t, flag_set_arg(&fs, 2), so_str(""));
    testing_want_equal(t, flag_set_arg(&fs, -1), so_str(""));

    // Parsing again starts over, and nothing is left with no arguments.
    testing_want_equal(t, flag_set_parse(&fs, (so_strings){0}), NULL);
    testing_want_equal(t, flag_set_args(&fs).len, 0);
}

static void test_defaults(testing_t* t) {
    // Defining a flag stores its default; parsing keeps the defaults of the
    // flags it doesn't see.
    flag_set fs = {0};
    so_int n = 0;
    so_string s = {0};
    double f = 0;
    flag_set_int(&fs, &n, so_str("n"), 42, so_str(""));
    flag_set_string(&fs, &s, so_str("s"), so_str("def"), so_str(""));
    flag_set_float64(&fs, &f, so_str("f"), 1.5, so_str(""));
    testing_want_equal(t, n, 42);
    testing_want_equal(t, s, so_str("def"));
    so_string args[] = {so_str("-s"), so_str("new")};
    testing_want_equal(t, flag_set_parse(&fs, so_make_slice(so_strings, args)), NULL);
    testing_want_equal(t, n, 42);
    testing_want_equal(t, s, so_str("new"));
    testing_want_true(t, f == 1.5);
}

static void test_int_size(testing_t* t) {
    // int and uint flags have the size of so_int and so_uint.
    so_byte buf[1024];
    bytes_buffer b = bytes_fixed_buffer((so_bytes){buf, 0, so_countof(buf)});
    flag_set fs = flag_new_set_output(so_str(""), bytes_buffer_as_writer(&b));
    so_int n;
    so_uint u;
    flag_set_int(&fs, &n, so_str("n"), 0, so_str(""));
    flag_set_uint(&fs, &u, so_str("u"), 0, so_str(""));
    so_string big[] = {so_str("-n"), so_str("2147483648")};
    so_string ubig[] = {so_str("-u"), so_str("4294967296")};
    if (sizeof(so_int) == 4) {
        testing_want_equal(t, flag_set_parse(&fs, so_make_slice(so_strings, big)), &flag_err_range);
        testing_want_equal(t, n, INT32_MAX);
        testing_want_equal(t, flag_set_parse(&fs, so_make_slice(so_strings, ubig)), &flag_err_range);
        testing_want_equal(t, u, UINT32_MAX);
    } else {
        testing_want_equal(t, flag_set_parse(&fs, so_make_slice(so_strings, big)), NULL);
        testing_want_equal(t, (int64_t)n, INT64_C(2147483648));
        testing_want_equal(t, flag_set_parse(&fs, so_make_slice(so_strings, ubig)), NULL);
        testing_want_equal(t, (uint64_t)u, UINT64_C(4294967296));
    }
}

// list is a user-defined flag type that collects its values.
typedef struct {
    so_string items[4];
    so_int len;
} list;

static so_error err_too_many = errors_new("too many items");

static so_error* list_set(void* self, so_string s) {
    list* l = self;
    if (l->len == so_countof(l->items)) return &err_too_many;
    l->items[l->len++] = s;
    return NULL;
}

static void test_user_defined(testing_t* t) {
    so_byte buf[1024];
    bytes_buffer out = bytes_fixed_buffer((so_bytes){buf, 0, so_countof(buf)});
    flag_set fs = flag_new_set_output(so_str("cmd"), bytes_buffer_as_writer(&out));
    list l = {0};
    flag_set_var(&fs, (flag_value){&l, list_set, so_str("item")}, so_str("v"), so_str("an item"));
    so_string args[] = {so_str("-v"), so_str("1"), so_str("-v=2"), so_str("--v"), so_str("3"), so_str("-v"), so_str("4")};
    testing_want_equal(t, flag_set_parse(&fs, so_make_slice(so_strings, args)), NULL);
    testing_want_equal(t, l.len, 4);
    testing_want_equal(t, l.items[0], so_str("1"));
    testing_want_equal(t, l.items[3], so_str("4"));
    testing_want_equal(t, bytes_buffer_string(&out), so_str(""));

    // The value's own error is returned and printed.
    testing_want_equal(t, flag_set_parse(&fs, (so_strings){args, 2, 2}), &err_too_many);
    testing_want_equal(t, bytes_buffer_string(&out),
                       so_str("invalid value \"1\" for flag -v: too many items\n"
                              "Usage of cmd:\n"
                              "  -v item\n"
                              "    \tan item\n"));
}

static so_error* bool_set(void* self, so_string s) {
    *(so_string*)self = s;
    return NULL;
}

static void test_user_defined_bool(testing_t* t) {
    // A user-defined flag of type "bool" takes no argument.
    so_byte buf[1024];
    bytes_buffer out = bytes_fixed_buffer((so_bytes){buf, 0, so_countof(buf)});
    flag_set fs = flag_new_set_output(so_str(""), bytes_buffer_as_writer(&out));
    so_string got = {0};
    flag_set_var(&fs, (flag_value){&got, bool_set, so_str("bool")}, so_str("v"), so_str("verbose"));
    flag_set_var(&fs, (flag_value){&got, bool_set, so_str("")}, so_str("value"), so_str("no type"));
    so_string args[] = {so_str("-v"), so_str("arg")};
    testing_want_equal(t, flag_set_parse(&fs, so_make_slice(so_strings, args)), NULL);
    testing_want_equal(t, got, so_str("true"));
    testing_want_equal(t, flag_set_arg(&fs, 0), so_str("arg"));
    so_string args2[] = {so_str("-v=maybe")};
    testing_want_equal(t, flag_set_parse(&fs, so_make_slice(so_strings, args2)), NULL);
    testing_want_equal(t, got, so_str("maybe"));

    // An unnamed set has a plain usage header; an empty type is "value".
    flag_set_usage(&fs);
    testing_want_equal(t, bytes_buffer_string(&out),
                       so_str("Usage:\n"
                              "  -v\tverbose\n"
                              "  -value value\n"
                              "    \tno type\n"));
}

static void test_invalid_define(testing_t* t) {
    flag_set fs = {0};
    bool b;
    flag_set_bool(&fs, &b, so_str("b"), false, so_str(""));
    testing_want_panic(t, flag_set_bool(&fs, &b, so_str("-b"), false, so_str("")));
    testing_want_panic(t, flag_set_bool(&fs, &b, so_str("a=b"), false, so_str("")));
    testing_want_panic(t, flag_set_bool(&fs, &b, so_str("b"), false, so_str("")));
}

static void test_max_flags(testing_t* t) {
    // The flags are kept sorted whatever the order of definition.
    static flag_set fs;
    fs = (flag_set){0};
    so_byte names[flag_max_flags][2];
    bool vals[flag_max_flags];
    for (so_int i = 0; i < flag_max_flags; i++) {
        so_int k = (i * 37) % flag_max_flags;  // a permutation
        names[i][0] = (so_byte)('0' + k / 10);
        names[i][1] = (so_byte)('0' + k % 10);
        flag_set_bool(&fs, &vals[i], (so_string){names[i], 2}, false, so_str(""));
    }
    for (so_int i = 1; i < flag_max_flags; i++) {
        testing_want_true(t, memcmp(fs.flags[i - 1].name.data, fs.flags[i].name.data, 2) < 0);
    }
    so_string args[] = {so_str("-00")};
    testing_want_equal(t, flag_set_parse(&fs, so_make_slice(so_strings, args)), NULL);
    testing_want_true(t, vals[0]);
    testing_want_panic(t, flag_set_bool(&fs, &vals[0], so_str("zz"), false, so_str("")));
}

static const testing_test tests[] = {
    {"parse", test_parse},
    {"args", test_args},
    {"defaults", test_defaults},
    {"int_size", test_int_size},
    {"user_defined", test_user_defined},
    {"user_defined_bool", test_user_defined_bool},
    {"invalid_define", test_invalid_define},
    {"max_flags", test_max_flags},
};

const testing_suite flag_tests = {"flag", tests, so_countof(tests)};
