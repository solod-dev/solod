#include "so/bytes/bytes.h"
#include "so/slog/slog.h"
#include "so/strings/strings.h"
#include "so/testing/testing.h"

static void example_text_handler(testing_t* t) {
    // A program would usually write to os_stderr().
    so_byte buf[256];
    bytes_buffer out = bytes_fixed_buffer((so_bytes){buf, 0, so_countof(buf)});
    slog_text_handler h = slog_new_text_handler(bytes_buffer_as_writer(&out), slog_level_info);
    slog_logger log = slog_new(slog_text_handler_as_handler(&h));

    slog_logger_info(&log, so_str("user logged in"),
                     slog_attrs_of(slog_str(so_str("user"), so_str("alice")), slog_int(so_str("id"), 42)));
    // Below the handler's level, nothing is written.
    slog_logger_debug(&log, so_str("details"), (slog_attrs){0});

    // The record starts with the current time, as in
    // time=2025-01-15T10:30:00.000Z.
    so_string s = bytes_buffer_string(&out);
    testing_want_true(t, strings_has_prefix(s, so_str("time=")));
    testing_want_true(t, strings_has_suffix(s, so_str(" level=INFO msg=\"user logged in\" user=alice id=42\n")));
}

static so_error err_timeout = errors_new("connection timed out");

static void example_attrs(testing_t* t) {
    so_byte buf[256];
    bytes_buffer out = bytes_fixed_buffer((so_bytes){buf, 0, so_countof(buf)});
    slog_text_handler h = slog_new_text_handler(bytes_buffer_as_writer(&out), slog_level_info);
    slog_handler handler = slog_text_handler_as_handler(&h);

    // Call a handler directly to see the format without a time.
    slog_record r = {
        .level = slog_level_error,
        .message = so_str("request failed"),
        .attrs = slog_attrs_of(slog_err(so_str("err"), &err_timeout), slog_bool(so_str("retry"), true),
                               slog_duration(so_str("elapsed"), 1500 * time_millisecond),
                               slog_float64(so_str("load"), 0.75)),
    };
    handler.handle(handler.self, &r);
    testing_want_equal(t, bytes_buffer_string(&out),
                       so_str("level=ERROR msg=\"request failed\" err=\"connection timed out\" "
                              "retry=true elapsed=1.5s load=0.75\n"));
}

// counter is a handler that counts the records at each named level.
typedef struct {
    so_int counts[4];
} counter;

static bool counter_enabled(void* self, slog_level level) {
    return level >= slog_level_info;
}

static so_error* counter_handle(void* self, const slog_record* r) {
    counter* c = self;
    so_int i = (r->level - slog_level_debug) / 4;
    if (i >= 0 && i < so_countof(c->counts)) c->counts[i]++;
    return NULL;
}

static void example_handler(testing_t* t) {
    counter c = {0};
    slog_logger log = slog_new((slog_handler){&c, counter_enabled, counter_handle});
    slog_logger_debug(&log, so_str("ignored"), (slog_attrs){0});
    slog_logger_info(&log, so_str("one"), (slog_attrs){0});
    slog_logger_warn(&log, so_str("two"), (slog_attrs){0});
    slog_logger_warn(&log, so_str("three"), (slog_attrs){0});
    testing_want_equal(t, c.counts[0], 0);  // debug
    testing_want_equal(t, c.counts[1], 1);  // info
    testing_want_equal(t, c.counts[2], 2);  // warn
}

static void example_discard_handler(testing_t* t) {
    // A logger with slog_discard_handler drops all records without formatting.
    slog_logger log = slog_new(slog_discard_handler);
    testing_want_true(t, !slog_logger_enabled(&log, slog_level_error));
    slog_logger_error(&log, so_str("dropped"), slog_attrs_of(slog_int(so_str("code"), 500)));
}

static const testing_test tests[] = {
    {"text_handler", example_text_handler},
    {"attrs", example_attrs},
    {"handler", example_handler},
    {"discard_handler", example_discard_handler},
};

const testing_suite slog_examples = {"slog_examples", tests, so_countof(tests)};
