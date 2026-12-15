// Package testing is a small test harness for the library. It depends only on
// builtin and mem, and works in hosted and freestanding builds.
//
// A test is a static function taking a testing_t pointer. Checks (testing_want...)
// report a failure and return true if the check passed. The test keeps
// running after a failed check; to stop it, return explicitly:
//
//	testing_want_equal(t, a, b);                    // like t.Error: keep going
//	if (!testing_want_equal(t, err, NULL)) return;  // like t.Fatal: stop
#pragma once

#include "so/builtin/builtin.h"
#include "so/mem/mem.h"

#if __STDC_HOSTED__
#include <setjmp.h>
#endif

// testing_t is the state of a running test.
typedef struct testing_t testing_t;

// --- Checks ---

// testing_want_equal reports a failure if got != want. It accepts integers, bools,
// so_string, and so_error*. Any other type is a compile error.
#define testing_want_equal(t, got, want)        \
    _Generic((got),                             \
        _Bool: testing__want_bool,              \
        char: testing__want_int,                \
        signed char: testing__want_int,         \
        short: testing__want_int,               \
        int: testing__want_int,                 \
        long: testing__want_int,                \
        long long: testing__want_int,           \
        unsigned char: testing__want_uint,      \
        unsigned short: testing__want_uint,     \
        unsigned int: testing__want_uint,       \
        unsigned long: testing__want_uint,      \
        unsigned long long: testing__want_uint, \
        so_string: testing__want_string,        \
        so_error*: testing__want_error)(        \
        (t), (got), (want), #got, __FILE__, __LINE__)

// testing_want_true reports a failure if cond is false.
#define testing_want_true(t, cond) testing__want_true((t), (cond), #cond, __FILE__, __LINE__)

// testing_want_panic reports a failure if evaluating expr does not panic.
// Freestanding and SO_NO_ASSERT builds skip the check without evaluating
// expr (most panics come from asserts, so expr would run unchecked).
#if __STDC_HOSTED__ && !defined(SO_NO_ASSERT)
#define testing_want_panic(t, expr) ({                                                    \
    jmp_buf testing_want_panic__jb;                                                       \
    volatile bool testing_want_panic__panicked = false;                                   \
    testing__panic_enter((t), &testing_want_panic__jb);                                   \
    if (setjmp(testing_want_panic__jb) == 0) {                                            \
        (void)(expr);                                                                     \
    } else {                                                                              \
        testing_want_panic__panicked = true;                                              \
    }                                                                                     \
    testing__panic_leave(t);                                                              \
    testing__want_panicked((t), testing_want_panic__panicked, #expr, __FILE__, __LINE__); \
})
#else
// sizeof type-checks expr without evaluating it.
#define testing_want_panic(t, expr) ((void)(t), (void)sizeof((expr), 0), true)
#endif

// --- Actions ---

// testing_fail logs msg and marks the test failed. The test keeps running.
void testing_fail(testing_t* t, const char* msg);

// testing_log records msg in the test log. The log
// is printed if the test fails or the run is verbose.
void testing_log(testing_t* t, const char* msg);

// testing_skip logs msg and marks the test skipped.
// The test must return afterwards.
void testing_skip(testing_t* t, const char* msg);

// testing_row sets the index of the current table row
// for table-driven tests. It is used to report failures as
// "file:line: row i: got ..., want ...".
void testing_row(testing_t* t, so_int i);

// testing_allocator returns an allocator that report leaks. After the test
// returns, the runner fails it if any allocation was not freed.
mem_allocator* testing_allocator(testing_t* t);

// --- Registration and running ---

// testing_test is a named test function.
typedef struct testing_test {
    const char* name;
    void (*fn)(testing_t* t);
} testing_test;

// testing_suite is the list of tests of one package.
typedef struct testing_suite {
    const char* name;
    const testing_test* tests;
    so_int len;
} testing_suite;

// testing_main runs the tests of every suite and returns the exit status (0 if
// every test passed). Arguments: -v prints every test; any other argument
// selects the tests whose full name ("pkg.testing_test") starts with it.
int testing_main(int argc, char** argv, const testing_suite* suites, so_int len);

// --- Internals used by the macros ---

bool testing__want_bool(testing_t* t, bool got, bool want, const char* expr, const char* file, int line);
bool testing__want_int(testing_t* t, long long got, long long want, const char* expr, const char* file, int line);
bool testing__want_uint(testing_t* t, unsigned long long got, unsigned long long want, const char* expr,
                        const char* file, int line);
bool testing__want_string(testing_t* t, so_string got, so_string want, const char* expr, const char* file, int line);
bool testing__want_error(testing_t* t, so_error* got, so_error* want, const char* expr, const char* file, int line);
bool testing__want_true(testing_t* t, bool cond, const char* expr, const char* file, int line);

#if __STDC_HOSTED__
void testing__panic_enter(testing_t* t, jmp_buf* jb);
void testing__panic_leave(testing_t* t);
bool testing__want_panicked(testing_t* t, bool panicked, const char* expr, const char* file, int line);
#endif
