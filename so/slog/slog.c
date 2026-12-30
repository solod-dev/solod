// Copyright 2022 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/slog/slog.h"
#include "so/strconv/strconv.h"

// --- Levels ---

so_string slog_level_string(slog_level l, so_bytes dst) {
    so_string base;
    slog_level val;
    if (l < slog_level_info) {
        base = so_str("DEBUG");
        val = l - slog_level_debug;
    } else if (l < slog_level_warn) {
        base = so_str("INFO");
        val = l - slog_level_info;
    } else if (l < slog_level_error) {
        base = so_str("WARN");
        val = l - slog_level_warn;
    } else {
        base = so_str("ERROR");
        val = l - slog_level_error;
    }
    so_bytes b = so_extend(so_slice(dst, 0, 0), base);
    if (val > 0) b = so_append(b, '+');
    if (val != 0) b = strconv_append_int(b, val, 10);
    return so_bytes_string(b);
}

// --- Handlers ---

static bool discard_enabled(void* self, slog_level level) {
    (void)self;
    (void)level;
    return false;
}

static so_error* discard_handle(void* self, const slog_record* r) {
    (void)self;
    (void)r;
    return NULL;
}

const slog_handler slog_discard_handler = {
    .self = NULL,
    .enabled = discard_enabled,
    .handle = discard_handle,
};

// --- Loggers ---

slog_logger slog_new(slog_handler h) {
    if (h.enabled == NULL || h.handle == NULL) so_panic("slog: handler without functions");
    return (slog_logger){h};
}

void slog_logger_log(const slog_logger* l, slog_level level, const char* msg, slog_attrs attrs) {
    so_assert(msg != NULL, "slog: null msg");
    if (!l->handler.enabled(l->handler.self, level)) return;
    slog_record r = {time_now(), so_make_string(msg), level, attrs};
    (void)l->handler.handle(l->handler.self, &r);
}

void slog_logger_debug(const slog_logger* l, const char* msg, slog_attrs attrs) {
    slog_logger_log(l, slog_level_debug, msg, attrs);
}

void slog_logger_info(const slog_logger* l, const char* msg, slog_attrs attrs) {
    slog_logger_log(l, slog_level_info, msg, attrs);
}

void slog_logger_warn(const slog_logger* l, const char* msg, slog_attrs attrs) {
    slog_logger_log(l, slog_level_warn, msg, attrs);
}

void slog_logger_error(const slog_logger* l, const char* msg, slog_attrs attrs) {
    slog_logger_log(l, slog_level_error, msg, attrs);
}

bool slog_logger_enabled(const slog_logger* l, slog_level level) {
    return l->handler.enabled(l->handler.self, level);
}
