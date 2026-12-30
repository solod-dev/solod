// Package slog provides structured logging, in which log records include a
// message, a severity level, and various other attributes expressed as
// key-value pairs. Ported from Go's log/slog.
//
// A logger passes each record to a handler, which decides what to do with
// it. The text handler writes records to an io_writer as key=value pairs:
//
//	os_file f = os_stderr();
//	slog_text_handler h = slog_new_text_handler(os_file_as_writer(&f), slog_level_info);
//	slog_logger log = slog_new(slog_text_handler_as_handler(&h));
//	slog_logger_info(&log, "hello", slog_int("count", 3));
//
// writes:
//
//	time=2025-01-15T10:30:00.000Z level=INFO msg=hello count=3
//
// The level macros (slog_logger_debug, slog_logger_info, slog_logger_warn,
// slog_logger_error) take zero or more slog_attr arguments directly. Use
// slog_logger_log to log at an arbitrary level or pass a prepared slog_attrs
// slice (build one with slog_attrs_of, or pass (slog_attrs){0} for none).
//
// Nothing in this package allocates memory. A logger with a text handler
// keeps no state between records, so it can log from several threads if
// its writer can be written from several threads.
#pragma once

#include "so/builtin/builtin.h"
#include "so/io/io.h"
#include "so/time/time.h"

// --- Levels ---

// slog_level is the importance or severity of a log event. The higher the
// level, the more important or severe the event. Any integer is a valid
// level; the named levels leave room for others between them.
typedef so_int slog_level;

enum {
    slog_level_debug = -4,
    slog_level_info = 0,
    slog_level_warn = 4,
    slog_level_error = 8,
};

enum {
    // The maximum length of a level name, as in "ERROR+9223372036854775799".
    slog_max_level_len = 25,
};

// slog_level_string writes a name for the level to dst and returns a view
// of it. A named level is written as its name ("INFO"), and any other as
// the closest lower named level and the difference ("WARN+2", "DEBUG-1").
// It panics if dst lacks capacity (slog_max_level_len is always enough).
so_string slog_level_string(slog_level l, so_bytes dst);

// --- Attributes ---

// slog_kind is the kind of a slog_value.
typedef enum slog_kind {
    slog_kind_bool,
    slog_kind_duration,
    slog_kind_error,
    slog_kind_float64,
    slog_kind_int64,
    slog_kind_string,
    slog_kind_time,
    slog_kind_uint64,
} slog_kind;

// slog_value is the value of an attribute: kind tells which field of the
// union holds it.
typedef struct slog_value {
    slog_kind kind;
    union {
        bool b;
        time_duration dur;
        so_error* err;  // may be NULL
        double f64;
        int64_t i64;
        so_string str;
        time_time time;
        uint64_t u64;
    };
} slog_value;

// slog_attr is a key-value pair.
typedef struct slog_attr {
    so_string key;
    slog_value value;
} slog_attr;

so_define_slice(slog_attrs, slog_attr);

// slog_attrs_of returns a slice of the given attributes, which lives until
// the end of the enclosing block:
//
//	slog_attrs_of(slog_str("user", name), slog_int("id", id))
#define slog_attrs_of(...) \
    ((slog_attrs){(slog_attr[]){__VA_ARGS__}, \
                  (so_int)(sizeof((slog_attr[]){__VA_ARGS__}) / sizeof(slog_attr)), \
                  (so_int)(sizeof((slog_attr[]){__VA_ARGS__}) / sizeof(slog_attr))})

// slog_bool returns an attribute for a bool.
static inline slog_attr slog_bool(const char* key, bool v) {
    so_assert(key != NULL, "slog: null key");
    return (slog_attr){so_make_string(key), {.kind = slog_kind_bool, .b = v}};
}

// slog_duration returns an attribute for a time_duration.
static inline slog_attr slog_duration(const char* key, time_duration v) {
    so_assert(key != NULL, "slog: null key");
    return (slog_attr){so_make_string(key), {.kind = slog_kind_duration, .dur = v}};
}

// slog_err returns an attribute for an error, which may be NULL.
static inline slog_attr slog_err(const char* key, so_error* v) {
    so_assert(key != NULL, "slog: null key");
    return (slog_attr){so_make_string(key), {.kind = slog_kind_error, .err = v}};
}

// slog_float64 returns an attribute for a floating-point number.
static inline slog_attr slog_float64(const char* key, double v) {
    so_assert(key != NULL, "slog: null key");
    return (slog_attr){so_make_string(key), {.kind = slog_kind_float64, .f64 = v}};
}

// slog_int64 returns an attribute for an int64_t.
static inline slog_attr slog_int64(const char* key, int64_t v) {
    so_assert(key != NULL, "slog: null key");
    return (slog_attr){so_make_string(key), {.kind = slog_kind_int64, .i64 = v}};
}

// slog_int returns an attribute for an so_int, of kind slog_kind_int64.
static inline slog_attr slog_int(const char* key, so_int v) {
    return slog_int64(key, v);
}

// slog_str returns an attribute for a string.
static inline slog_attr slog_str(const char* key, so_string v) {
    so_assert(key != NULL, "slog: null key");
    return (slog_attr){so_make_string(key), {.kind = slog_kind_string, .str = v}};
}

// slog_cstr returns an attribute for a NUL-terminated C string, which must
// not be NULL.
static inline slog_attr slog_cstr(const char* key, const char* v) {
    so_assert(v != NULL, "slog_cstr: null string");
    return slog_str(key, so_make_string(v));
}

// slog_time returns an attribute for a time_time.
static inline slog_attr slog_time(const char* key, time_time v) {
    so_assert(key != NULL, "slog: null key");
    return (slog_attr){so_make_string(key), {.kind = slog_kind_time, .time = v}};
}

// slog_uint64 returns an attribute for a uint64_t.
static inline slog_attr slog_uint64(const char* key, uint64_t v) {
    so_assert(key != NULL, "slog: null key");
    return (slog_attr){so_make_string(key), {.kind = slog_kind_uint64, .u64 = v}};
}

// --- Handlers ---

// slog_record holds information about a log event. The message and the
// attributes are views of the logger's arguments, valid only while the
// handler handles the record.
typedef struct slog_record {
    time_time time;  // the zero time if there is none
    so_string message;
    slog_level level;
    slog_attrs attrs;
} slog_record;

// slog_handler handles log records produced by a logger. A typical handler
// may print log records to the standard error, or write them to a file, or
// pass them on to another handler.
//
// enabled reports whether the handler handles records at the given level.
// handle handles a record; a logger calls it only if enabled returns true,
// and discards the error it returns.
typedef struct slog_handler {
    void* self;
    bool (*enabled)(void* self, slog_level level);
    so_error* (*handle)(void* self, const slog_record* r);
} slog_handler;

// slog_text_handler is a handler that writes records to an io_writer as
// a sequence of key=value pairs separated by spaces and followed by
// a newline. Its fields are private.
typedef struct slog_text_handler {
    io_writer w;
    slog_level level;
} slog_text_handler;

// slog_new_text_handler returns a text handler that writes to w and handles
// only records at or above the given level.
//
// A record is written as time, level and message, then the record's
// attributes:
//
//	time=2025-01-15T10:30:00.000Z level=WARN msg="disk full" free=0 path=/var
//
// The time is in RFC 3339 format with millisecond precision (omitted if zero).
// The message, keys and string values are quoted with strconv_quote if they
// are empty or contain spaces, '=', '"', or characters that are not printable
// or not valid UTF-8. Times are written like the record's time, durations with
// time_duration_string, floats in the shortest 'g' format, and errors as their
// message ("<nil>" for NULL).
//
// Each record is written with one call to w if it fits in 1 KiB, and
// in pieces of up to 1 KiB otherwise. Writes of different threads may
// then interleave.
slog_text_handler slog_new_text_handler(io_writer w, slog_level level);

// slog_text_handler_as_handler returns h as a slog_handler.
slog_handler slog_text_handler_as_handler(slog_text_handler* h);

// slog_discard_handler is a handler that discards all log output.
// Its enabled method always returns false, and its handle method succeeds
// without doing anything.
extern const slog_handler slog_discard_handler;

// --- Loggers ---

// slog_logger records structured information about each call to its log
// functions. For each call, it creates a record and passes it to its
// handler. Its fields are private.
typedef struct slog_logger {
    slog_handler handler;
} slog_logger;

// slog_new returns a logger with the given handler. It panics if the
// handler has no functions.
slog_logger slog_new(slog_handler h);

// slog_logger_log logs a message at the given level with the given
// attributes, if the handler is enabled at that level. The record gets the
// current time.
void slog_logger_log(const slog_logger* l, slog_level level, const char* msg, slog_attrs attrs);

// slog_logger_debug logs at slog_level_debug with zero or more slog_attr arguments.
#define slog_logger_debug(l, msg, ...) slog_logger_log((l), slog_level_debug, (msg), slog_attrs_of(__VA_ARGS__))

// slog_logger_info logs at slog_level_info with zero or more slog_attr arguments.
#define slog_logger_info(l, msg, ...) slog_logger_log((l), slog_level_info, (msg), slog_attrs_of(__VA_ARGS__))

// slog_logger_warn logs at slog_level_warn with zero or more slog_attr arguments.
#define slog_logger_warn(l, msg, ...) slog_logger_log((l), slog_level_warn, (msg), slog_attrs_of(__VA_ARGS__))

// slog_logger_error logs at slog_level_error with zero or more slog_attr arguments.
#define slog_logger_error(l, msg, ...) slog_logger_log((l), slog_level_error, (msg), slog_attrs_of(__VA_ARGS__))

// slog_logger_enabled reports whether the logger's handler handles records
// at the given level.
bool slog_logger_enabled(const slog_logger* l, slog_level level);
