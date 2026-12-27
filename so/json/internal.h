// Internal helpers shared between the files of so/json.
#pragma once

#include "so/json/json.h"

enum {
    json__default_buf_size = 4096,
    json__min_buf_size = 16,
    json__max_empty_read = 100,
};

json__buf json__buf_fixed(mem_allocator* a, so_bytes doc);
json__buf json__buf_stream(mem_allocator* a, io_reader r, so_int buf_size, so_int max_tok);
bool json__buf_fill(json__buf* b);
void json__buf_free(json__buf* b);

static inline bool json__buf_owned(const json__buf* b) {
    return b->r.read != NULL;
}

static inline int json__buf_peek(json__buf* b) {
    if (b->cur < b->end) {
        return (int)b->buf.data[b->cur];
    }
    if (!json__buf_fill(b)) {
        return -1;
    }
    return (int)b->buf.data[b->cur];
}

static inline void json__buf_advance(json__buf* b) {
    b->cur++;
}

static inline void json__buf_hold(json__buf* b) {
    b->mark = b->cur;
    b->holding = true;
}

static inline so_bytes json__buf_take(json__buf* b) {
    so_bytes tok = so_slice(b->buf, b->mark, b->cur);
    b->holding = false;
    b->mark = b->cur;
    return tok;
}
