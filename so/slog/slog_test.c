#include "so/bytes/bytes.h"
#include "so/slog/slog.h"
#include "so/strings/strings.h"
#include "so/testing/testing.h"

// --- Output and handlers for the tests ---

// sink is a writer that collects what is written and counts the writes. If
// fail is set, every write fails.
typedef struct {
    so_byte data[16384];
    so_int len;
    so_int writes;
    bool fail;
} sink;

static so_error err_write = errors_new("write failed");

static so_error* sink_write(void* self, so_bytes p, so_int* n) {
    sink* s = self;
    s->writes++;
    if (s->fail) {
        if (n != NULL) *n = 0;
        return &err_write;
    }
    so_assert(s->len + p.len <= so_countof(s->data), "sink is full");
    memcpy(s->data + s->len, p.data, (size_t)p.len);
    s->len += p.len;
    if (n != NULL) *n = p.len;
    return NULL;
}

static io_writer sink_writer(sink* s) {
    return (io_writer){s, sink_write};
}

static so_string sink_string(const sink* s) {
    return (so_string){s->data, s->len};
}

// recorder is a handler that keeps the last record it handled.
typedef struct {
    slog_level level;
    so_int calls;
    slog_record last;
} recorder;

static bool recorder_enabled(void* self, slog_level level) {
    recorder* r = self;
    return level >= r->level;
}

static so_error* recorder_handle(void* self, const slog_record* rec) {
    recorder* r = self;
    r->calls++;
    r->last = *rec;
    return NULL;
}

static slog_handler recorder_handler(recorder* r) {
    return (slog_handler){r, recorder_enabled, recorder_handle};
}

// --- Text handler, compared with Go (see gen/slog) ---

static so_error err_boom = errors_new("boom");
static so_error err_spaced = errors_new("file not found");

// attr_spec is an attribute of a case: kind tells which fields hold the
// value. Floats are in u as bits, durations in i, and times in sec, nsec
// and off.
typedef struct {
    slog_kind kind;
    so_string key;
    bool b;
    int64_t i;
    uint64_t u;
    so_string s;
    int64_t sec;
    int32_t nsec;
    int32_t off;
    so_error* err;
} attr_spec;

typedef struct {
    int64_t sec;
    int32_t nsec;
    int32_t off;
    bool zero;  // the record has the zero time
    slog_level level;
    so_string msg;
    attr_spec attrs[9];
    so_int nattrs;
    so_string out;
} text_case;
static const text_case text_cases[] = {
#include "so/slog/testdata/text.inc"
};

static time_time make_time(int64_t sec, int32_t nsec, int32_t off) {
    return time_time_in(time_unix(sec, nsec), off);
}

static slog_attr make_attr(const attr_spec* a) {
    const char* key = (const char*)a->key.data;
    switch (a->kind) {
        case slog_kind_bool:
            return slog_bool(key, a->b);
        case slog_kind_duration:
            return slog_duration(key, a->i);
        case slog_kind_error:
            return slog_err(key, a->err);
        case slog_kind_float64: {
            double f;
            memcpy(&f, &a->u, sizeof(f));
            return slog_float64(key, f);
        }
        case slog_kind_int64:
            return slog_int64(key, a->i);
        case slog_kind_string:
            return slog_str(key, a->s);
        case slog_kind_time:
            return slog_time(key, make_time(a->sec, a->nsec, a->off));
        case slog_kind_uint64:
            return slog_uint64(key, a->u);
    }
    so_panic("bad kind");
}

static void test_text(testing_t* t) {
    static sink out;
    for (so_int i = 0; i < so_countof(text_cases); i++) {
        testing_row(t, i);
        const text_case* c = &text_cases[i];
        slog_attr attrs[9];
        for (so_int j = 0; j < c->nattrs; j++) attrs[j] = make_attr(&c->attrs[j]);
        slog_record r = {
            .time = c->zero ? (time_time){0} : make_time(c->sec, c->nsec, c->off),
            .message = c->msg,
            .level = c->level,
            .attrs = {attrs, c->nattrs, c->nattrs},
        };
        out = (sink){0};
        slog_text_handler th = slog_new_text_handler(sink_writer(&out), slog_level_debug);
        slog_handler h = slog_text_handler_as_handler(&th);
        testing_want_equal(t, h.handle(h.self, &r), NULL);
        testing_want_equal(t, sink_string(&out), c->out);
        // One write for a record that fits the 1 KiB buffer, and nearly
        // full writes otherwise.
        if (c->out.len <= 1024) {
            testing_want_equal(t, out.writes, 1);
        } else {
            testing_want_true(t, out.writes > 1 && out.writes <= c->out.len / 1000 + 1);
        }
    }
}

// --- Other tests ---

static void test_level_string(testing_t* t) {
    so_byte buf[slog_max_level_len];
    so_bytes dst = so_make_slice(so_bytes, buf);
    testing_want_equal(t, slog_level_string(slog_level_debug, dst), so_str("DEBUG"));
    testing_want_equal(t, slog_level_string(slog_level_info, dst), so_str("INFO"));
    testing_want_equal(t, slog_level_string(slog_level_warn, dst), so_str("WARN"));
    testing_want_equal(t, slog_level_string(slog_level_error, dst), so_str("ERROR"));
    testing_want_equal(t, slog_level_string(slog_level_warn + 2, dst), so_str("WARN+2"));
    testing_want_equal(t, slog_level_string(slog_level_debug - 1, dst), so_str("DEBUG-1"));

    // The extremes fit in slog_max_level_len.
    so_int max = (so_int)(((uint64_t)1 << (sizeof(so_int) * 8 - 1)) - 1);
    so_string s = slog_level_string(max, dst);
    testing_want_true(t, strings_has_prefix(s, so_str("ERROR+")));
    s = slog_level_string(-max - 1, dst);
    testing_want_true(t, strings_has_prefix(s, so_str("DEBUG-")));
    if (sizeof(so_int) == 8) {
        testing_want_equal(t, slog_level_string(max, dst), so_str("ERROR+9223372036854775799"));
        testing_want_equal(t, s.len, slog_max_level_len);
    }
    testing_want_panic(t, slog_level_string(slog_level_warn, (so_bytes){buf, 0, 3}));
}

static void test_attrs(testing_t* t) {
    slog_attr a = slog_int("n", -3);
    testing_want_equal(t, a.key, so_str("n"));
    testing_want_true(t, a.value.kind == slog_kind_int64);
    testing_want_equal(t, a.value.i64, -3);
    a = slog_str("s", so_str("v"));
    testing_want_true(t, a.value.kind == slog_kind_string);
    testing_want_equal(t, a.value.str, so_str("v"));
    a = slog_cstr("c", "v");
    testing_want_equal(t, a.key, so_str("c"));
    testing_want_true(t, a.value.kind == slog_kind_string);
    testing_want_equal(t, a.value.str, so_str("v"));
    a = slog_err("e", &err_boom);
    testing_want_true(t, a.value.kind == slog_kind_error);
    testing_want_equal(t, a.value.err, &err_boom);

    slog_attrs attrs = slog_attrs_of(slog_bool("a", true), slog_uint64("b", 7));
    testing_want_equal(t, attrs.len, 2);
    testing_want_equal(t, attrs.data[1].key, so_str("b"));
    testing_want_equal(t, attrs.data[1].value.u64, 7);

    testing_want_panic(t, slog_int(NULL, 1));
    testing_want_panic(t, slog_cstr("c", NULL));
}

static void test_logger(testing_t* t) {
    recorder rec = {.level = slog_level_info};
    slog_logger log = slog_new(recorder_handler(&rec));
    time_time before = time_now();
    slog_attrs attrs = slog_attrs_of(slog_int("n", 1));
    slog_logger_warn(&log, "msg", attrs);
    testing_want_equal(t, rec.calls, 1);
    testing_want_equal(t, rec.last.level, slog_level_warn);
    testing_want_equal(t, rec.last.message, so_str("msg"));
    testing_want_true(t, rec.last.attrs.data == attrs.data);  // a view
    testing_want_equal(t, rec.last.attrs.len, 1);
    testing_want_true(t, !time_time_before(rec.last.time, before));

    slog_logger_info(&log, "i", (slog_attrs){0});
    testing_want_equal(t, rec.last.level, slog_level_info);
    testing_want_equal(t, rec.last.attrs.len, 0);
    slog_logger_error(&log, "e", (slog_attrs){0});
    testing_want_equal(t, rec.last.level, slog_level_error);
    slog_logger_log(&log, slog_level_info + 1, "l", (slog_attrs){0});
    testing_want_equal(t, rec.last.level, slog_level_info + 1);
    testing_want_equal(t, rec.calls, 4);

    // Below the handler's level, nothing is handled.
    slog_logger_debug(&log, "d", (slog_attrs){0});
    slog_logger_log(&log, slog_level_info - 1, "d", (slog_attrs){0});
    testing_want_equal(t, rec.calls, 4);
    testing_want_true(t, !slog_logger_enabled(&log, slog_level_debug));
    testing_want_true(t, slog_logger_enabled(&log, slog_level_info));

    testing_want_panic(t, slog_logger_info(&log, NULL, (slog_attrs){0}));
    testing_want_panic(t, slog_logger_debug(&log, NULL, (slog_attrs){0}));
}

static void test_new_panics(testing_t* t) {
    testing_want_panic(t, slog_new((slog_handler){0}));
}

static void test_discard_handler(testing_t* t) {
    slog_logger log = slog_new(slog_discard_handler);
    testing_want_true(t, !slog_logger_enabled(&log, slog_level_debug));
    testing_want_true(t, !slog_logger_enabled(&log, slog_level_info));
    testing_want_true(t, !slog_logger_enabled(&log, slog_level_warn));
    testing_want_true(t, !slog_logger_enabled(&log, slog_level_error));
    so_int max = (so_int)(((uint64_t)1 << (sizeof(so_int) * 8 - 1)) - 1);
    testing_want_true(t, !slog_logger_enabled(&log, max));

    slog_logger_error(&log, "ignored", slog_attrs_of(slog_int("n", 1)));

    slog_record r = {.level = slog_level_error, .message = so_str("direct")};
    testing_want_equal(t, slog_discard_handler.handle(slog_discard_handler.self, &r), NULL);
}

static void test_text_level(testing_t* t) {
    static sink out;
    out = (sink){0};
    slog_text_handler th = slog_new_text_handler(sink_writer(&out), slog_level_warn);
    slog_logger log = slog_new(slog_text_handler_as_handler(&th));
    testing_want_true(t, !slog_logger_enabled(&log, slog_level_info));
    testing_want_true(t, slog_logger_enabled(&log, slog_level_warn));
    slog_logger_info(&log, "dropped", (slog_attrs){0});
    testing_want_equal(t, out.writes, 0);
    slog_logger_error(&log, "kept", slog_attrs_of(slog_int("n", 1)));
    testing_want_equal(t, out.writes, 1);
    so_string s = sink_string(&out);
    testing_want_true(t, strings_has_prefix(s, so_str("time=")));
    testing_want_true(t, strings_has_suffix(s, so_str("Z level=ERROR msg=kept n=1\n")));
}

static void test_text_write_error(testing_t* t) {
    static sink out;
    out = (sink){.fail = true};
    slog_text_handler th = slog_new_text_handler(sink_writer(&out), slog_level_info);
    slog_handler h = slog_text_handler_as_handler(&th);
    slog_record r = {.message = so_str("hi")};
    testing_want_equal(t, h.handle(h.self, &r), &err_write);
    testing_want_equal(t, out.writes, 1);

    // After a failed write, the rest of a long record is dropped.
    so_byte long_msg[3000];
    memset(long_msg, 'x', sizeof(long_msg));
    r.message = (so_string){long_msg, so_countof(long_msg)};
    out.writes = 0;
    testing_want_equal(t, h.handle(h.self, &r), &err_write);
    testing_want_equal(t, out.writes, 1);

    // The logger discards the error.
    slog_logger log = slog_new(h);
    slog_logger_info(&log, "hi", (slog_attrs){0});
    testing_want_equal(t, out.writes, 2);
}

static void test_text_unlike_go(testing_t* t) {
    // Strings with runes beyond Latin-1 that are spaces or not printable
    // are quoted, but the runes are not escaped (see strconv_is_print).
    static sink out;
    out = (sink){0};
    slog_text_handler th = slog_new_text_handler(sink_writer(&out), slog_level_info);
    slog_handler h = slog_text_handler_as_handler(&th);
    slog_record r = {.message = so_str("a\u3000b")};
    h.handle(h.self, &r);
    testing_want_equal(t, sink_string(&out), so_str("level=INFO msg=\"a\u3000b\"\n"));  // Go: "a\u3000b"
}

static const testing_test tests[] = {
    {"text", test_text},
    {"level_string", test_level_string},
    {"attrs", test_attrs},
    {"logger", test_logger},
    {"new_panics", test_new_panics},
    {"discard_handler", test_discard_handler},
    {"text_level", test_text_level},
    {"text_write_error", test_text_write_error},
    {"text_unlike_go", test_text_unlike_go},
};

const testing_suite slog_tests = {"slog", tests, so_countof(tests)};
