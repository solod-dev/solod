#include "so/json/internal.h"

json__buf json__buf_fixed(mem_allocator* a, so_bytes doc) {
    return (json__buf){
        .a = a,
        .buf = doc,
        .end = doc.len,
    };
}

json__buf json__buf_stream(mem_allocator* a, io_reader r, so_int buf_size, so_int max_tok) {
    if (buf_size == 0) buf_size = json__default_buf_size;
    if (max_tok == 0) max_tok = json_max_token_size;

    so_int min_size = buf_size < json__min_buf_size ? json__min_buf_size : buf_size;
    if (max_tok < json__min_buf_size) max_tok = json__min_buf_size;

    // A max_tok-byte token needs one extra byte to detect its end, but the
    // buffer is never shrunk below min_size to enforce a smaller max_tok.
    so_int max_size = min_size;
    if (max_tok >= min_size) {
        so_assert(max_tok < PTRDIFF_MAX, "json: max_token_size overflow");
        max_size = max_tok + 1;
    }
    if (min_size >= max_tok) {
        min_size = max_size;  // large enough for any token, so it never grows
    }

    return (json__buf){
        .a = a,
        .r = r,
        .min_size = min_size,
        .max_size = max_size,
    };
}

bool json__buf_fill(json__buf* b) {
    if (b->err != NULL || b->r.read == NULL) {
        return false;
    }

    // While a token is held, keep it. Otherwise drop everything consumed.
    so_int keep = b->holding ? b->mark : b->cur;

    if (b->buf.data == NULL) {
        b->buf = mem_make_slice(b->a, so_bytes, b->min_size, b->min_size);
    }

    // Compact: slide live bytes to the front.
    if (keep > 0) {
        so_int live = b->end - keep;
        if (live > 0) {
            memmove(b->buf.data, b->buf.data + keep, (size_t)live);
        }
        b->end -= keep;
        b->cur -= keep;
        b->mark -= keep;
    }

    // Grow if compaction did not free any room (a token filling the buffer).
    if (b->end == b->buf.len) {
        if (b->buf.len >= b->max_size) {
            b->err = &json_err_too_long;
            return false;
        }
        so_int new_size = b->buf.len <= b->max_size / 2 ? b->buf.len * 2 : b->max_size;
        so_byte* data = (so_byte*)mem_realloc(b->a, b->buf.data, b->buf.cap, new_size, 1);
        b->buf = (so_bytes){data, new_size, new_size};
    }

    // Read, tolerating a bounded number of empty reads.
    for (int i = 0; i < json__max_empty_read; i++) {
        so_int n = 0;
        so_error* err = io_reader_read(b->r, so_slice(b->buf, b->end, b->buf.len), &n);
        if (n > 0) {
            b->end += n;
            return true;
        }
        if (err != NULL) {
            b->err = err;
            return false;
        }
    }
    b->err = &io_err_no_progress;
    return false;
}

void json__buf_free(json__buf* b) {
    if (!json__buf_owned(b)) {
        return;
    }
    if (b->buf.data != NULL) {
        mem_delete_slice(b->a, b->buf);
    }
    b->buf = (so_bytes){0};
    b->r = (io_reader){0};
    b->cur = 0;
    b->end = 0;
    b->mark = 0;
    b->holding = false;
}
