// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/flag/flag.h"
#include "so/fmt/fmt.h"
#include "so/strconv/strconv.h"
#include "so/strings/strings.h"

#if __STDC_HOSTED__
#include "so/os/os.h"
#endif

so_error flag_err_help = errors_new("flag: help requested");
so_error flag_err_not_found = errors_new("flag: flag provided but not defined");
so_error flag_err_syntax = errors_new("flag: bad flag syntax");
so_error flag_err_parse = errors_new("parse error");
so_error flag_err_range = errors_new("value out of range");

static const so_string bool_type = so_str("bool");

// --- Output ---

// vprintf_out formats to f's output: f->output or, if it is zero,
// the standard error in a hosted environment.
static void vprintf_out(flag_set* f, const char* format, fmt_args args) {
    if (f->output.write != NULL) {
        fmt_vfprintf(f->output, format, args);
        return;
    }
#if __STDC_HOSTED__
    os_file e = os_stderr();
    fmt_vfprintf(os_file_as_writer(&e), format, args);
#endif
}

#define printf_out(f, format, ...) vprintf_out(f, format, fmt_args_of(__VA_ARGS__))

// print_out writes s to f's output.
static void print_out(flag_set* f, so_string s) {
    if (s.len > 0) printf_out(f, "%s", fmt_str(s));
}

// print_usage writes s to f's output, indenting the lines after the first
// to the column of the usage messages.
static void print_usage(flag_set* f, so_string s) {
    so_string line;
    bool first = true;
    strings_seq it = strings_split_seq(s, so_str("\n"));
    while (strings_seq_next(&it, &line)) {
        if (!first) print_out(f, so_str("\n    \t"));
        print_out(f, line);
        first = false;
    }
}

void flag_set_usage(flag_set* f) {
    if (f->name.len == 0) {
        print_out(f, so_str("Usage:\n"));
    } else {
        printf_out(f, "Usage of %s:\n", fmt_str(f->name));
    }
    flag_set_print_defaults(f);
}

void flag_set_print_defaults(flag_set* f) {
    for (so_int i = 0; i < f->nflag; i++) {
        const flag_flag* fl = &f->flags[i];
        // The type name is the first `quoted` word of the usage message, or
        // else the name of the value's type.
        so_string usage = fl->usage, type = fl->value.type, after = {0};
        if (so_string_eq(type, bool_type)) {
            type = (so_string){0};
        } else if (type.len == 0) {
            type = so_str("value");
        }
        so_int q = strings_index_byte(usage, '`');
        if (q >= 0) {
            so_string rest = so_string_slice(usage, q + 1, usage.len);
            so_int e = strings_index_byte(rest, '`');
            if (e >= 0) {
                type = so_string_slice(rest, 0, e);
                after = so_string_slice(rest, e + 1, rest.len);
                usage = so_string_slice(usage, 0, q);
            }
        }

        printf_out(f, "  -%s", fmt_str(fl->name));
        // n counts the bytes before the usage message.
        so_int n = 3 + fl->name.len;
        if (type.len > 0) {
            printf_out(f, " %s", fmt_str(type));
            n += 1 + type.len;
        }
        // Boolean flags of one ASCII letter are so common we treat them
        // specially, putting their usage on the same line.
        if (n <= 4) {  // space, space, '-', 'x'.
            print_out(f, so_str("\t"));
        } else {
            // Four spaces before the tab triggers good alignment for both
            // 4- and 8-space tab stops.
            print_out(f, so_str("\n    \t"));
        }
        print_usage(f, usage);
        if (after.data != NULL) {
            print_usage(f, type);
            print_usage(f, after);
        }
        print_out(f, so_str("\n"));
    }
}

// --- Defining flags ---

flag_set flag_new_set(so_string name) {
    return (flag_set){.name = name};
}

flag_set flag_new_set_output(so_string name, io_writer output) {
    return (flag_set){.output = output, .name = name};
}

// find returns the index of the flag named name, or -1 if none exists.
static so_int find(const flag_set* f, so_string name) {
    for (so_int i = 0; i < f->nflag; i++) {
        if (so_string_eq(f->flags[i].name, name)) return i;
    }
    return -1;
}

void flag_set_var(flag_set* f, flag_value v, so_string name, so_string usage) {
    if (name.len > 0 && name.data[0] == '-') so_panic("flag: name begins with -");
    if (strings_index_byte(name, '=') >= 0) so_panic("flag: name contains =");
    if (find(f, name) >= 0) so_panic("flag: flag redefined");
    if (f->nflag >= flag_max_flags) so_panic("flag: too many flags");
    // Keep the flags sorted by name, for flag_set_print_defaults.
    so_int i = f->nflag;
    for (; i > 0 && strings_compare(f->flags[i - 1].name, name) > 0; i--) f->flags[i] = f->flags[i - 1];
    f->flags[i] = (flag_flag){name, usage, v};
    f->nflag++;
}

// num_error converts a strconv error to the error of the flag package.
static so_error* num_error(so_error* err) {
    if (err == &strconv_err_syntax) return &flag_err_parse;
    if (err == &strconv_err_range) return &flag_err_range;
    return err;
}

// The set functions of the flag types store the parsed value even on error.

static so_error* set_bool(void* self, so_string s) {
    so_error* err = strconv_parse_bool(s, self);
    return err != NULL ? &flag_err_parse : NULL;
}

void flag_set_bool(flag_set* f, bool* p, so_string name, bool value, so_string usage) {
    *p = value;
    flag_set_var(f, (flag_value){p, set_bool, bool_type}, name, usage);
}

static so_error* set_int(void* self, so_string s) {
    int64_t v;
    so_error* err = strconv_parse_int(s, 0, (so_int)sizeof(so_int) * 8, &v);
    *(so_int*)self = (so_int)v;
    return num_error(err);
}

void flag_set_int(flag_set* f, so_int* p, so_string name, so_int value, so_string usage) {
    *p = value;
    flag_set_var(f, (flag_value){p, set_int, so_str("int")}, name, usage);
}

static so_error* set_int64(void* self, so_string s) {
    return num_error(strconv_parse_int(s, 0, 64, self));
}

void flag_set_int64(flag_set* f, int64_t* p, so_string name, int64_t value, so_string usage) {
    *p = value;
    flag_set_var(f, (flag_value){p, set_int64, so_str("int")}, name, usage);
}

static so_error* set_uint(void* self, so_string s) {
    uint64_t v;
    so_error* err = strconv_parse_uint(s, 0, (so_int)sizeof(so_uint) * 8, &v);
    *(so_uint*)self = (so_uint)v;
    return num_error(err);
}

void flag_set_uint(flag_set* f, so_uint* p, so_string name, so_uint value, so_string usage) {
    *p = value;
    flag_set_var(f, (flag_value){p, set_uint, so_str("uint")}, name, usage);
}

static so_error* set_uint64(void* self, so_string s) {
    return num_error(strconv_parse_uint(s, 0, 64, self));
}

void flag_set_uint64(flag_set* f, uint64_t* p, so_string name, uint64_t value, so_string usage) {
    *p = value;
    flag_set_var(f, (flag_value){p, set_uint64, so_str("uint")}, name, usage);
}

static so_error* set_float64(void* self, so_string s) {
    return num_error(strconv_parse_float(s, 64, self));
}

void flag_set_float64(flag_set* f, double* p, so_string name, double value, so_string usage) {
    *p = value;
    flag_set_var(f, (flag_value){p, set_float64, so_str("float")}, name, usage);
}

static so_error* set_string(void* self, so_string s) {
    *(so_string*)self = s;
    return NULL;
}

void flag_set_string(flag_set* f, so_string* p, so_string name, so_string value, so_string usage) {
    *p = value;
    flag_set_var(f, (flag_value){p, set_string, so_str("string")}, name, usage);
}

// --- Parsing ---

// fail ends the error message the caller printed, prints the usage
// message, and returns err.
static so_error* fail(flag_set* f, so_error* err) {
    print_out(f, so_str("\n"));
    flag_set_usage(f);
    return err;
}

// parse_one parses one flag. It stores in *seen whether a flag was seen.
static so_error* parse_one(flag_set* f, bool* seen) {
    *seen = false;
    if (f->args.len == 0) return NULL;
    so_string s = f->args.data[0];
    if (s.len < 2 || s.data[0] != '-') return NULL;
    so_int minuses = 1;
    if (s.data[1] == '-') {
        minuses++;
        if (s.len == 2) {  // "--" terminates the flags
            f->args = so_slice(f->args, 1, f->args.len);
            return NULL;
        }
    }
    so_string name = so_string_slice(s, minuses, s.len);
    if (name.len == 0 || name.data[0] == '-' || name.data[0] == '=') {
        printf_out(f, "bad flag syntax: %s", fmt_str(s));
        return fail(f, &flag_err_syntax);
    }

    // It's a flag. Does it have an argument?
    f->args = so_slice(f->args, 1, f->args.len);
    bool has_value = false;
    so_string value = {0};
    so_int eq = strings_index_byte(so_string_slice(name, 1, name.len), '=');  // equals cannot be first
    if (eq >= 0) {
        value = so_string_slice(name, eq + 2, name.len);
        has_value = true;
        name = so_string_slice(name, 0, eq + 1);
    }

    so_int i = find(f, name);
    if (i < 0) {
        if (so_string_eq(name, so_str("help")) || so_string_eq(name, so_str("h"))) {
            // Special case for a nice help message.
            flag_set_usage(f);
            return &flag_err_help;
        }
        printf_out(f, "flag provided but not defined: -%s", fmt_str(name));
        return fail(f, &flag_err_not_found);
    }

    flag_value v = f->flags[i].value;
    if (so_string_eq(v.type, bool_type)) {
        // A boolean flag doesn't need an argument.
        if (has_value) {
            so_error* err = v.set(v.self, value);
            if (err != NULL) {
                printf_out(f, "invalid boolean value \"%s\" for -%s: %v", fmt_str(value), fmt_str(name), fmt_err(err));
                return fail(f, err);
            }
        } else {
            so_error* err = v.set(v.self, so_str("true"));
            if (err != NULL) {
                printf_out(f, "invalid boolean flag %s: %v", fmt_str(name), fmt_err(err));
                return fail(f, err);
            }
        }
    } else {
        // It must have a value, which might be the next argument.
        if (!has_value && f->args.len > 0) {
            has_value = true;
            value = f->args.data[0];
            f->args = so_slice(f->args, 1, f->args.len);
        }
        if (!has_value) {
            printf_out(f, "flag needs an argument: -%s", fmt_str(name));
            return fail(f, &flag_err_syntax);
        }
        so_error* err = v.set(v.self, value);
        if (err != NULL) {
            printf_out(f, "invalid value \"%s\" for flag -%s: %v", fmt_str(value), fmt_str(name), fmt_err(err));
            return fail(f, err);
        }
    }
    *seen = true;
    return NULL;
}

so_error* flag_set_parse(flag_set* f, so_strings args) {
    f->args = args;
    for (;;) {
        bool seen;
        so_error* err = parse_one(f, &seen);
        if (err != NULL) return err;
        if (!seen) return NULL;
    }
}

so_strings flag_set_args(const flag_set* f) {
    return f->args;
}

so_string flag_set_arg(const flag_set* f, so_int i) {
    if (i < 0 || i >= f->args.len) return (so_string){0};
    return f->args.data[i];
}
