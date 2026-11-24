#include "so/testing/testing.h"

// log_size is the size of the per-test log buffer. A longer log is truncated.
#define log_size 8192

struct testing_t {
    const char* suite;
    const char* name;
    bool failed;
    bool skipped;
    so_int row;  // -1 if not in a table row

    // testing_log buffer, printed after the test if it failed or the run is verbose.
    char log[log_size];
    so_int log_len;
    bool log_truncated;

    // Leak tracking.
    mem_allocator alloc;
    so_int live_blocks;
    so_int live_bytes;

#if __STDC_HOSTED__
    jmp_buf* panic_jump;
    so_panic_handler prev_panic;
#endif
};

// --- Output ---

static void out(const char* s) {
    so_string str = so_string_from_cstr(s);
    so_write_out(str.data, str.len);
}

// --- testing_log formatting ---

static void log_bytes(testing_t* t, const char* p, so_int n) {
    so_int room = log_size - t->log_len;
    if (n > room) {
        n = room;
        t->log_truncated = true;
    }
    memcpy(t->log + t->log_len, p, (size_t)n);
    t->log_len += n;
}

static void log_str(testing_t* t, const char* s) {
    so_string str = so_string_from_cstr(s);
    log_bytes(t, (const char*)str.data, str.len);
}

static void log_uint(testing_t* t, unsigned long long u) {
    char buf[24];
    int i = sizeof(buf);
    do {
        buf[--i] = (char)('0' + u % 10);
        u /= 10;
    } while (u > 0);
    log_bytes(t, buf + i, (so_int)sizeof(buf) - i);
}

static void log_int(testing_t* t, long long n) {
    if (n < 0) {
        log_str(t, "-");
        log_uint(t, 0ull - (unsigned long long)n);
    } else {
        log_uint(t, (unsigned long long)n);
    }
}

// log_quoted writes s as a double-quoted string, escaping quotes, backslashes,
// control characters, and non-ASCII bytes.
static void log_quoted(testing_t* t, const so_byte* p, so_int n) {
    static const char hex[] = "0123456789abcdef";
    log_str(t, "\"");
    for (so_int i = 0; i < n; i++) {
        so_byte c = p[i];
        char esc[4] = {'\\', 0, 0, 0};
        switch (c) {
            case '"':
                esc[1] = '"';
                log_bytes(t, esc, 2);
                break;
            case '\\':
                esc[1] = '\\';
                log_bytes(t, esc, 2);
                break;
            case '\n':
                esc[1] = 'n';
                log_bytes(t, esc, 2);
                break;
            case '\r':
                esc[1] = 'r';
                log_bytes(t, esc, 2);
                break;
            case '\t':
                esc[1] = 't';
                log_bytes(t, esc, 2);
                break;
            default:
                if (c >= 0x20 && c < 0x7f) {
                    log_bytes(t, (const char*)&c, 1);
                } else {
                    esc[1] = 'x';
                    esc[2] = hex[c >> 4];
                    esc[3] = hex[c & 0xf];
                    log_bytes(t, esc, 4);
                }
        }
    }
    log_str(t, "\"");
}

// log_line starts a log line: "    file:line: row N: ".
static void log_line(testing_t* t, const char* file, int line) {
    log_str(t, "    ");
    if (file != NULL) {
        // Show only the base name, like Go.
        const char* base = file;
        for (const char* c = file; *c != '\0'; c++) {
            if (*c == '/' || *c == '\\') base = c + 1;
        }
        log_str(t, base);
        log_str(t, ":");
        log_int(t, line);
        log_str(t, ": ");
    }
    if (t->row >= 0) {
        log_str(t, "row ");
        log_int(t, t->row);
        log_str(t, ": ");
    }
}

// --- Actions ---

void testing_fail(testing_t* t, const char* msg) {
    log_line(t, NULL, 0);
    log_str(t, msg);
    log_str(t, "\n");
    t->failed = true;
}

void testing_log(testing_t* t, const char* msg) {
    log_line(t, NULL, 0);
    log_str(t, msg);
    log_str(t, "\n");
}

void testing_skip(testing_t* t, const char* msg) {
    testing_log(t, msg);
    t->skipped = true;
}

void testing_row(testing_t* t, so_int i) {
    t->row = i;
}

// --- Checks ---

// fail_head starts the message of a failed check: "file:line: expr = ".
static void fail_head(testing_t* t, const char* expr, const char* file, int line) {
    t->failed = true;
    log_line(t, file, line);
    log_str(t, expr);
    log_str(t, " = ");
}

bool testing__want_bool(testing_t* t, bool got, bool want, const char* expr, const char* file, int line) {
    if (got == want) return true;
    fail_head(t, expr, file, line);
    log_str(t, got ? "true" : "false");
    log_str(t, want ? ", want true\n" : ", want false\n");
    return false;
}

bool testing__want_int(testing_t* t, long long got, long long want, const char* expr, const char* file, int line) {
    if (got == want) return true;
    fail_head(t, expr, file, line);
    log_int(t, got);
    log_str(t, ", want ");
    log_int(t, want);
    log_str(t, "\n");
    return false;
}

bool testing__want_uint(testing_t* t, unsigned long long got, unsigned long long want, const char* expr,
                        const char* file, int line) {
    if (got == want) return true;
    fail_head(t, expr, file, line);
    log_uint(t, got);
    log_str(t, ", want ");
    log_uint(t, want);
    log_str(t, "\n");
    return false;
}

bool testing__want_string(testing_t* t, so_string got, so_string want, const char* expr, const char* file, int line) {
    if (so_string_eq(got, want)) return true;
    fail_head(t, expr, file, line);
    log_quoted(t, got.data, got.len);
    log_str(t, ", want ");
    log_quoted(t, want.data, want.len);
    log_str(t, "\n");
    return false;
}

static void log_error(testing_t* t, so_error* err) {
    if (err == NULL) {
        log_str(t, "NULL");
    } else {
        log_str(t, "error(");
        log_quoted(t, (const so_byte*)err->msg, so_string_from_cstr(err->msg).len);
        log_str(t, ")");
    }
}

bool testing__want_error(testing_t* t, so_error* got, so_error* want, const char* expr, const char* file, int line) {
    if (got == want) return true;
    fail_head(t, expr, file, line);
    log_error(t, got);
    log_str(t, ", want ");
    log_error(t, want);
    log_str(t, "\n");
    return false;
}

bool testing__want_true(testing_t* t, bool cond, const char* expr, const char* file, int line) {
    if (cond) return true;
    t->failed = true;
    log_line(t, file, line);
    log_str(t, expr);
    log_str(t, " is false\n");
    return false;
}

// --- Panics ---

#if __STDC_HOSTED__

// current is the running test. The panic handler has no context argument,
// so it finds the jump target through this pointer.
static testing_t* current;

static void jump_panic(const char* msg, const char* file, int line) {
    (void)msg;
    (void)file;
    (void)line;
    longjmp(*current->panic_jump, 1);
}

void testing__panic_enter(testing_t* t, jmp_buf* jb) {
    t->panic_jump = jb;
    t->prev_panic = so_set_panic_handler(jump_panic);
}

void testing__panic_leave(testing_t* t) {
    so_set_panic_handler(t->prev_panic);
    t->panic_jump = NULL;
}

bool testing__want_panicked(testing_t* t, bool panicked, const char* expr, const char* file, int line) {
    if (panicked) return true;
    t->failed = true;
    log_line(t, file, line);
    log_str(t, expr);
    log_str(t, " did not panic\n");
    return false;
}

#endif  // __STDC_HOSTED__

// --- Leak tracking ---

static void* track_alloc(void* self, so_int size, so_int align) {
    testing_t* t = self;
    void* p = mem_system.alloc(mem_system.self, size, align);
    if (p != NULL) {
        t->live_blocks++;
        t->live_bytes += size;
    }
    return p;
}

static void* track_realloc(void* self, void* ptr, so_int old_size, so_int new_size, so_int align) {
    testing_t* t = self;
    void* p = mem_system.realloc(mem_system.self, ptr, old_size, new_size, align);
    if (p != NULL) {
        t->live_bytes += new_size - old_size;
    }
    return p;
}

static void track_free(void* self, void* ptr, so_int size, so_int align) {
    testing_t* t = self;
    mem_system.free(mem_system.self, ptr, size, align);
    t->live_blocks--;
    t->live_bytes -= size;
}

mem_allocator* testing_allocator(testing_t* t) {
    return &t->alloc;
}

// --- Running ---

typedef struct {
    bool verbose;
    const char* filter;
} options;

// matches reports whether the full name suite.name starts with filter.
static bool matches(const char* suite, const char* name, const char* filter) {
    if (filter == NULL) return true;
    const char* f = filter;
    for (const char* s = suite; *s != '\0'; s++, f++) {
        if (*f == '\0') return true;
        if (*f != *s) return false;
    }
    if (*f == '\0') return true;
    if (*f++ != '.') return false;
    for (const char* s = name; *s != '\0'; s++, f++) {
        if (*f == '\0') return true;
        if (*f != *s) return false;
    }
    return *f == '\0';
}

// run_test runs one test and prints its result. Returns false if it failed.
static bool run_test(testing_t* t, const char* suite, const testing_test* test, options opts) {
    *t = (testing_t){
        .suite = suite,
        .name = test->name,
        .row = -1,
    };
    t->alloc = (mem_allocator){
        .alloc = track_alloc,
        .realloc = track_realloc,
        .free = track_free,
        .self = t,
    };
#if __STDC_HOSTED__
    current = t;
#endif

    test->fn(t);

    if (t->live_blocks != 0 || t->live_bytes != 0) {
        t->row = -1;
        t->failed = true;
        log_line(t, NULL, 0);
        log_str(t, "leaked ");
        log_int(t, t->live_bytes);
        log_str(t, " bytes in ");
        log_int(t, t->live_blocks);
        log_str(t, " blocks\n");
    }

    const char* status = t->failed ? "--- FAIL: " : t->skipped ? "--- SKIP: "
                                                               : "--- PASS: ";
    if (t->failed || opts.verbose) {
        out(status);
        out(suite);
        out(".");
        out(test->name);
        out("\n");
        so_write_out((const so_byte*)t->log, t->log_len);
        if (t->log_truncated) out("    (log truncated)\n");
    }
    return !t->failed;
}

// run_suite runs the selected tests of a suite and prints a summary line.
// Returns false if any test failed.
static bool run_suite(testing_t* t, const testing_suite* suite, options opts) {
    so_int ran = 0, failed = 0;
    for (so_int i = 0; i < suite->len; i++) {
        const testing_test* test = &suite->tests[i];
        if (!matches(suite->name, test->name, opts.filter)) continue;
        ran++;
        if (!run_test(t, suite->name, test, opts)) failed++;
    }
    if (ran == 0) return true;

    // Reuse the log buffer to format the summary line.
    t->log_len = 0;
    t->row = -1;
    log_str(t, failed > 0 ? "FAIL " : "ok   ");
    log_str(t, suite->name);
    log_str(t, " (");
    log_int(t, ran);
    log_str(t, " tests");
    if (failed > 0) {
        log_str(t, ", ");
        log_int(t, failed);
        log_str(t, " failed");
    }
    log_str(t, ")\n");
    so_write_out((const so_byte*)t->log, t->log_len);
    return failed == 0;
}

int testing_main(int argc, char** argv, const testing_suite* suites, so_int len) {
    options opts = {0};
    for (int i = 1; i < argc; i++) {
        if (argv[i][0] == '-' && argv[i][1] == 'v' && argv[i][2] == '\0') {
            opts.verbose = true;
        } else {
            opts.filter = argv[i];
        }
    }

    // testing_t holds the log buffer, so keep it out of the stack.
    static testing_t t;
    bool ok = true;
    for (so_int i = 0; i < len; i++) {
        if (!run_suite(&t, &suites[i], opts)) ok = false;
    }
    out(ok ? "PASS\n" : "FAIL\n");
    return ok ? 0 : 1;
}
