// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Package flag implements command-line flag parsing. Ported from Go's flag.
//
// # Usage
//
// Define flags on a flag_set, giving the variable that stores each value,
// then parse the arguments after the program name:
//
//	so_strings args = os_args(a, argc, argv);
//	flag_set fs = flag_new_set(args.data[0]);
//	so_int n;
//	flag_set_int(&fs, &n, so_str("n"), 10, so_str("number of items"));
//	so_error* err = flag_set_parse(&fs, so_slice(args, 1, args.len));
//	if (err == &flag_err_help) os_exit(0);
//	if (err) os_exit(2);
//
// After parsing, the arguments following the flags are available from
// flag_set_args.
//
// # Command line flag syntax
//
// The following forms are permitted:
//
//	-flag
//	--flag   // double dashes are also permitted
//	-flag=x
//	-flag x  // non-boolean flags only
//
// One or two dashes may be used; they are equivalent. The last form is not
// permitted for boolean flags because the meaning of the command
//
//	cmd -x *
//
// where * is a Unix shell wildcard, will change if there is a file called
// 0, false, etc. You must use the -flag=false form to turn off a boolean
// flag.
//
// Flag parsing stops just before the first non-flag argument ("-" is a
// non-flag argument) or after the terminator "--".
//
// Integer flags accept 1234, 0664, 0x1234 and may be negative. Boolean
// flags may be:
//
//	1, 0, t, f, T, F, true, false, TRUE, FALSE, True, False
//
// Nothing in this package allocates memory. String values, names and usage
// messages are views: the strings they come from must outlive the flag set.
#pragma once

#include "so/builtin/builtin.h"
#include "so/io/io.h"

// --- Errors ---

// flag_err_help is returned by flag_set_parse if the -help or -h flag is
// invoked but no such flag is defined.
extern so_error flag_err_help;

// flag_err_not_found is returned by flag_set_parse for a flag that is not
// defined.
extern so_error flag_err_not_found;

// flag_err_syntax is returned by flag_set_parse for a malformed flag, such
// as ---x or -=x, or a non-boolean flag with no value.
extern so_error flag_err_syntax;

// flag_err_parse is returned by flag_set_parse if a flag's value fails to
// parse, such as an invalid integer for an int flag.
extern so_error flag_err_parse;

// flag_err_range is returned by flag_set_parse if a flag's value is out of
// range.
extern so_error flag_err_range;

// --- Values ---

// flag_value is the dynamic value stored in a flag, for flags of types the
// package doesn't define.
//
// set parses s and stores the value in self, returning an error if s is not
// valid. type names the type in the usage message; empty means "value". The
// type "bool" makes a boolean flag, which takes no argument (-flag sets it
// to "true") and has no type in the usage message.
typedef struct flag_value {
    void* self;
    so_error* (*set)(void* self, so_string s);
    so_string type;
} flag_value;

// --- Flag sets ---

// flag_max_flags is the maximum number of flags in a flag set.
enum { flag_max_flags = 64 };

// flag_flag is a defined flag. Its fields are private.
typedef struct flag_flag {
    so_string name;
    so_string usage;
    flag_value value;
} flag_flag;

// flag_set is a set of defined flags, such as the flags of a program or of
// one of its subcommands. The zero flag_set is an empty set with no name,
// like flag_new_set(so_str("")). Flag names must be unique within a set.
// Its fields are private.
typedef struct flag_set {
    io_writer output;
    so_string name;
    so_strings args;
    so_int nflag;
    flag_flag flags[flag_max_flags];  // sorted by name
} flag_set;

// flag_new_set returns an empty flag set with the given name. If the name
// is not empty, it is printed in the usage message. Usage and error messages
// go to the standard error in a hosted environment, and nowhere otherwise.
flag_set flag_new_set(so_string name);

// flag_new_set_output is like flag_new_set, but usage and error messages
// go to output.
flag_set flag_new_set_output(so_string name, io_writer output);

// flag_set_bool defines a bool flag with the given name, default value, and
// usage message. p points to the variable that stores the flag's value.
//
// Defining a flag panics if the name begins with '-', contains '=', is
// already defined, or if the set already has flag_max_flags flags.
void flag_set_bool(flag_set* f, bool* p, so_string name, bool value, so_string usage);

// flag_set_int defines an so_int flag, like flag_set_bool.
void flag_set_int(flag_set* f, so_int* p, so_string name, so_int value, so_string usage);

// flag_set_int64 defines an int64_t flag, like flag_set_bool.
void flag_set_int64(flag_set* f, int64_t* p, so_string name, int64_t value, so_string usage);

// flag_set_uint defines an so_uint flag, like flag_set_bool.
void flag_set_uint(flag_set* f, so_uint* p, so_string name, so_uint value, so_string usage);

// flag_set_uint64 defines a uint64_t flag, like flag_set_bool.
void flag_set_uint64(flag_set* f, uint64_t* p, so_string name, uint64_t value, so_string usage);

// flag_set_float64 defines a double flag, like flag_set_bool.
void flag_set_float64(flag_set* f, double* p, so_string name, double value, so_string usage);

// flag_set_string defines a string flag, like flag_set_bool. The value is
// a view of the argument that sets it, or of the default.
void flag_set_string(flag_set* f, so_string* p, so_string name, so_string value, so_string usage);

// flag_set_var defines a flag with the given name and usage message, whose
// type and value are given by v. The default value is the initial value of
// the variable behind v.
void flag_set_var(flag_set* f, flag_value v, so_string name, so_string usage);

// flag_set_parse parses flags from args, which should not include the
// program name. Call it after all flags are defined and before the
// program uses them.
//
// On failure, it prints an error message and the usage message to f's
// output and returns the error: flag_err_not_found, flag_err_syntax, or the
// error from setting the value, like flag_err_parse or flag_err_range.
// For -help or -h, if no such flag is defined, it prints the usage message
// and returns flag_err_help.
so_error* flag_set_parse(flag_set* f, so_strings args);

// flag_set_args returns the arguments remaining after the flags, a view of
// the args given to flag_set_parse.
so_strings flag_set_args(const flag_set* f);

// flag_set_arg returns the i'th argument remaining after the flags, or an
// empty string if there is no such argument.
so_string flag_set_arg(const flag_set* f, so_int i);

// flag_set_usage prints a usage message with f's name and its flags
// to f's output. flag_set_parse calls it when parsing fails.
void flag_set_usage(flag_set* f);

// flag_set_print_defaults prints the flags of f, sorted by name, to f's
// output. For an int flag x, the output has the form:
//
//	  -x int
//	    	usage-message-for-x
//
// A one-letter boolean flag gets its usage message on the same line. The
// first `quoted` word of the usage message, if any, is the type name
// shown for the flag, and the quotes are removed from the message:
//
//	flag_set_string(&fs, &file, so_str("i"), so_str(""), so_str("search `directory` for files"));
//
// prints
//
//	  -i directory
//	    	search directory for files
//
// The output doesn't include the default values.
void flag_set_print_defaults(flag_set* f);
