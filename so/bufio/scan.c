// Copyright 2013 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/bufio/bufio.h"
#include "so/bytes/bytes.h"
#include "so/utf8/utf8.h"

// max_consecutive_empty_reads is how many empty reads or empty tokens at
// EOF scan accepts before giving up. Same as in reader.c.
enum { max_consecutive_empty_reads = 100 };

// start_buf_size is the size of the initial allocation for the buffer.
enum { start_buf_size = 4096 };

so_error bufio_err_too_long = errors_new("bufio.Scanner: token too long");
so_error bufio_err_negative_advance = errors_new("bufio.Scanner: SplitFunc returns negative advance count");
so_error bufio_err_advance_too_far = errors_new("bufio.Scanner: SplitFunc returns advance count beyond input");
so_error bufio_err_bad_read_count = errors_new("bufio.Scanner: Read returned impossible count");
so_error bufio_err_final_token = errors_new("final token");

bufio_scanner bufio_new_scanner(mem_allocator* a, io_reader r) {
    return bufio_new_scanner_size(a, r, bufio_max_scan_token_size);
}

bufio_scanner bufio_new_scanner_size(mem_allocator* a, io_reader r, so_int max) {
    if (max <= 0) max = bufio_max_scan_token_size;
    return (bufio_scanner){
        .a = a,
        .r = r,
        .split = bufio_scan_lines,
        .max_token_size = max,
    };
}

bufio_scanner bufio_fixed_scanner(so_bytes buf, io_reader r) {
    so_assert(buf.cap > 0, "bufio_fixed_scanner: zero-capacity buffer");
    buf.len = buf.cap;
    return (bufio_scanner){
        .r = r,
        .split = bufio_scan_lines,
        .max_token_size = buf.cap,
        .buf = buf,
    };
}

void bufio_scanner_free(bufio_scanner* s) {
    if (s->a != NULL) mem_delete_slice(s->a, s->buf);
    s->buf = (so_bytes){0};
    s->token = (so_bytes){0};
    s->start = s->end = 0;
}

so_bytes bufio_scanner_bytes(const bufio_scanner* s) {
    return s->token;
}

so_string bufio_scanner_text(const bufio_scanner* s) {
    return so_bytes_string(s->token);
}

so_error* bufio_scanner_err(const bufio_scanner* s) {
    if (s->err == &io_eof) return NULL;
    return s->err;
}

// set_err records the first error encountered.
static void set_err(bufio_scanner* s, so_error* err) {
    if (s->err == NULL || s->err == &io_eof) s->err = err;
}

// consume consumes n bytes of the buffer. It reports whether the advance
// was legal.
static bool consume(bufio_scanner* s, so_int n) {
    if (n < 0) {
        set_err(s, &bufio_err_negative_advance);
        return false;
    }
    if (n > s->end - s->start) {
        set_err(s, &bufio_err_advance_too_far);
        return false;
    }
    s->start += n;
    return true;
}

// grow replaces a full buffer with a larger one. It reports whether the
// buffer could grow. A fixed buffer never grows: its length is the
// maximum token size.
static bool grow(bufio_scanner* s) {
    so_int len = s->buf.len;
    if (len >= s->max_token_size) {
        set_err(s, &bufio_err_too_long);
        return false;
    }
    // Double the size, but not beyond the maximum (and without overflow).
    so_int new_size = len == 0 ? start_buf_size : len > s->max_token_size / 2 ? s->max_token_size
                                                                              : len * 2;
    if (new_size > s->max_token_size) new_size = s->max_token_size;
    so_assert(s->a != NULL, "bufio_scanner_scan: no allocator to grow the buffer");
    so_bytes new_buf = mem_make_slice(s->a, so_bytes, new_size, new_size);
    so_copy(new_buf, so_slice(s->buf, s->start, s->end));
    mem_delete_slice(s->a, s->buf);
    s->buf = new_buf;
    s->end -= s->start;
    s->start = 0;
    return true;
}

bool bufio_scanner_scan(bufio_scanner* s) {
    if (s->done) return false;
    s->scan_called = true;
    // Loop until we have a token.
    for (;;) {
        // See if we can get a token with what we already have.
        // If we've run out of data but have an error, give the split function
        // a chance to recover any remaining, possibly empty token.
        if (s->end > s->start || s->err != NULL) {
            so_int adv = 0;
            so_bytes token = {0};
            so_error* err = s->split(so_slice(s->buf, s->start, s->end), s->err != NULL, &adv, &token);
            if (err != NULL) {
                if (err == &bufio_err_final_token) {
                    s->token = token;
                    s->done = true;
                    // When token is not nil, it means the scanning stops
                    // with a trailing token, and thus the return value
                    // should be true to indicate the existence of the token.
                    return token.data != NULL;
                }
                set_err(s, err);
                return false;
            }
            if (!consume(s, adv)) return false;
            s->token = token;
            if (token.data != NULL) {
                if (s->err == NULL || adv > 0) {
                    s->empties = 0;
                } else {
                    // Returning tokens not advancing input at EOF.
                    s->empties++;
                    if (s->empties > max_consecutive_empty_reads) {
                        so_panic("bufio: too many empty tokens without progressing");
                    }
                }
                return true;
            }
        }
        // We cannot generate a token with what we are holding.
        // If we've already hit EOF or an I/O error, we are done.
        if (s->err != NULL) {
            // Shut it down.
            s->start = 0;
            s->end = 0;
            return false;
        }
        // Must read more data.
        // First, shift data to beginning of buffer if there's lots of empty
        // space or space is needed.
        if (s->start > 0 && (s->end == s->buf.len || s->start > s->buf.len / 2)) {
            so_copy(s->buf, so_slice(s->buf, s->start, s->end));
            s->end -= s->start;
            s->start = 0;
        }
        // Is the buffer full? If so, resize.
        if (s->end == s->buf.len && !grow(s)) return false;
        // Finally we can read some input. Make sure we don't get stuck with
        // a misbehaving reader. Officially we don't need to do this, but
        // let's be extra careful: the scanner is for safe, simple jobs.
        for (so_int loop = 0;;) {
            so_int n = 0;
            so_error* err = io_reader_read(s->r, so_slice(s->buf, s->end, s->buf.len), &n);
            if (n < 0 || s->buf.len - s->end < n) {
                set_err(s, &bufio_err_bad_read_count);
                break;
            }
            s->end += n;
            if (err != NULL) {
                set_err(s, err);
                break;
            }
            if (n > 0) {
                s->empties = 0;
                break;
            }
            loop++;
            if (loop > max_consecutive_empty_reads) {
                set_err(s, &io_err_no_progress);
                break;
            }
        }
    }
}

void bufio_scanner_split(bufio_scanner* s, bufio_split_func split) {
    if (s->scan_called) so_panic("bufio: split called after scan");
    s->split = split;
}

// --- Split functions ---

so_error* bufio_scan_bytes(so_bytes data, bool at_eof, so_int* advance, so_bytes* token) {
    *advance = 0;
    *token = (so_bytes){0};
    if (at_eof && data.len == 0) return NULL;
    *advance = 1;
    *token = so_slice(data, 0, 1);
    return NULL;
}

// error_rune is the UTF-8 encoding of utf8_rune_error.
static so_byte error_rune[] = {0xEF, 0xBF, 0xBD};

so_error* bufio_scan_runes(so_bytes data, bool at_eof, so_int* advance, so_bytes* token) {
    *advance = 0;
    *token = (so_bytes){0};
    if (at_eof && data.len == 0) return NULL;

    // Fast path 1: ASCII.
    if (data.data[0] < utf8_rune_self) {
        *advance = 1;
        *token = so_slice(data, 0, 1);
        return NULL;
    }

    // Fast path 2: Correct UTF-8 decode without error.
    so_int width;
    utf8_decode_rune(data, &width);
    if (width > 1) {
        // It's a valid encoding. Width cannot be one for a correctly encoded
        // non-ASCII rune.
        *advance = width;
        *token = so_slice(data, 0, width);
        return NULL;
    }

    // We know it's an error: we have width==1 and implicitly
    // r==utf8_rune_error. Is the error because there wasn't a full rune to
    // be decoded? utf8_full_rune distinguishes correctly between erroneous
    // and incomplete encodings.
    if (!at_eof && !utf8_full_rune(data)) {
        // Incomplete; get more bytes.
        return NULL;
    }

    // We have a real UTF-8 encoding error. Return a properly encoded error
    // rune but advance only one byte. This matches the behavior of decoding
    // an incorrectly encoded string rune by rune.
    *advance = 1;
    *token = so_make_slice(so_bytes, error_rune);
    return NULL;
}

// drop_cr drops a terminal \r from the data.
static so_bytes drop_cr(so_bytes data) {
    if (data.len > 0 && data.data[data.len - 1] == '\r') return so_slice(data, 0, data.len - 1);
    return data;
}

so_error* bufio_scan_lines(so_bytes data, bool at_eof, so_int* advance, so_bytes* token) {
    *advance = 0;
    *token = (so_bytes){0};
    if (at_eof && data.len == 0) return NULL;
    so_int i = bytes_index_byte(data, '\n');
    if (i >= 0) {
        // We have a full newline-terminated line.
        *advance = i + 1;
        *token = drop_cr(so_slice(data, 0, i));
        return NULL;
    }
    // If we're at EOF, we have a final, non-terminated line. Return it.
    if (at_eof) {
        *advance = data.len;
        *token = drop_cr(data);
        return NULL;
    }
    // Request more data.
    return NULL;
}

// is_space reports whether the character is a Unicode white space
// character. We avoid dependency on the unicode package, but check validity
// of the implementation in the tests.
static bool is_space(so_rune r) {
    if (r <= 0x00FF) {
        // Obvious ASCII ones: \t through \r plus space. Plus two Latin-1 oddballs.
        switch (r) {
            case ' ':
            case '\t':
            case '\n':
            case '\v':
            case '\f':
            case '\r':
            case 0x0085:
            case 0x00A0:
                return true;
        }
        return false;
    }
    // High-valued ones.
    if (0x2000 <= r && r <= 0x200a) return true;
    switch (r) {
        case 0x1680:
        case 0x2028:
        case 0x2029:
        case 0x202f:
        case 0x205f:
        case 0x3000:
            return true;
    }
    return false;
}

so_error* bufio_scan_words(so_bytes data, bool at_eof, so_int* advance, so_bytes* token) {
    *advance = 0;
    *token = (so_bytes){0};
    // Skip leading spaces.
    so_int start = 0;
    for (so_int width = 0; start < data.len; start += width) {
        so_rune r = utf8_decode_rune(so_slice(data, start, data.len), &width);
        if (!is_space(r)) break;
    }
    // Scan until space, marking end of word.
    for (so_int width = 0, i = start; i < data.len; i += width) {
        so_rune r = utf8_decode_rune(so_slice(data, i, data.len), &width);
        if (is_space(r)) {
            *advance = i + width;
            *token = so_slice(data, start, i);
            return NULL;
        }
    }
    // If we're at EOF, we have a final, non-empty, non-terminated word.
    // Return it.
    if (at_eof && data.len > start) {
        *advance = data.len;
        *token = so_slice(data, start, data.len);
        return NULL;
    }
    // Request more data.
    *advance = start;
    return NULL;
}
