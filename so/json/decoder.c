#include "so/json/internal.h"
#include "so/strconv/strconv.h"
#include "so/utf8/utf8.h"

// Each nesting frame packs its container kind (high nibble) and token count
// state (low nibble):
//   0 = empty (no tokens yet)
//   1 = odd count (after key in object, or >= 1 token in array/top)
//   2 = non-zero even count (after value in object, or >= 2 tokens in array)
enum {
    frame_top = 0x00,
    frame_obj = 0x10,
    frame_arr = 0x20,
    frame_mask = 0xF0,
    count_mask = 0x0F,
};

static inline uint8_t frame_kind(uint8_t entry) {
    return (uint8_t)(entry & frame_mask);
}

static inline uint8_t frame_count(uint8_t entry) {
    return (uint8_t)(entry & count_mask);
}

static inline void bump_count(json_decoder* d) {
    uint8_t entry = d->stack[d->depth];
    uint8_t cnt = frame_count(entry);
    uint8_t next = (cnt == 1) ? 2 : 1;
    d->stack[d->depth] = (uint8_t)((entry & frame_mask) | next);
}

static so_error* buf_err(const json_decoder* d) {
    if (d->b.err != NULL && d->b.err != &io_eof) {
        return d->b.err;
    }
    return NULL;
}

static bool expect_kind(json_decoder* d, json_kind k) {
    if (json_decoder_err(d) != NULL) {
        return false;
    }
    if (d->knd != k) {
        d->err = &json_err_kind;
        return false;
    }
    return true;
}

static void skip_ws(json_decoder* d) {
    for (;;) {
        int cur = json__buf_peek(&d->b);
        if (cur == ' ' || cur == '\t' || cur == '\n' || cur == '\r') {
            json__buf_advance(&d->b);
            continue;
        }
        return;
    }
}

static bool push_frame(json_decoder* d, uint8_t frame) {
    if (d->depth >= json_max_depth) {
        d->err = &json_err_depth;
        return false;
    }
    d->depth++;
    d->stack[d->depth] = frame;
    return true;
}

static void pop_frame(json_decoder* d) {
    if (d->depth > 0) {
        d->depth--;
    }
}

static void set_container(json_decoder* d, json_kind k) {
    d->knd = k;
    d->tok = (so_bytes){0};
    json__buf_advance(&d->b);
}

static bool expect_sep(json_decoder* d, so_byte ch) {
    if (json__buf_peek(&d->b) != (int)ch) {
        d->err = &json_err_syntax;
        return false;
    }
    json__buf_advance(&d->b);
    skip_ws(d);
    if (json__buf_peek(&d->b) < 0) {
        d->err = &json_err_syntax;
        return false;
    }
    return true;
}

static bool transition(json_decoder* d) {
    uint8_t entry = d->stack[d->depth];
    uint8_t frame = frame_kind(entry);
    uint8_t cnt = frame_count(entry);
    if (frame == frame_arr) {
        if (json__buf_peek(&d->b) == ']') {
            return true;
        }
        if (cnt > 0) {
            if (!expect_sep(d, ',')) {
                return false;
            }
            int cur = json__buf_peek(&d->b);
            if (cur < 0 || cur == ']') {
                d->err = &json_err_syntax;  // trailing comma
                return false;
            }
        }
        return true;
    }
    if (frame == frame_obj) {
        if (cnt == 1) {
            return expect_sep(d, ':');  // value position
        }
        if (json__buf_peek(&d->b) == '}') {
            return true;
        }
        if (cnt > 0) {
            if (!expect_sep(d, ',')) {
                return false;
            }
        }
        if (json__buf_peek(&d->b) != '"') {
            d->err = &json_err_syntax;  // object key must be a string
            return false;
        }
        return true;
    }
    return true;  // top level: a single root value
}

static int hex4(so_bytes buf, so_int i) {
    if (i + 4 > buf.len) {
        return -1;
    }
    int val = 0;
    for (so_int j = 0; j < 4; j++) {
        so_byte c = buf.data[i + j];
        val <<= 4;
        if (c >= '0' && c <= '9') {
            val |= (int)(c - '0');
        } else if (c >= 'a' && c <= 'f') {
            val |= (int)(c - 'a') + 10;
        } else if (c >= 'A' && c <= 'F') {
            val |= (int)(c - 'A') + 10;
        } else {
            return -1;
        }
    }
    return val;
}

// unescape_u decodes a \uXXXX escape (r points at 'u' in src), writing UTF-8
// into dst starting at *w and updating *w. Returns the updated read cursor
// (pointing at the last consumed byte), or -1 on error.
static so_int unescape_u(so_bytes dst, so_bytes src, so_int* w, so_int r) {
    int hi = hex4(src, r + 1);
    if (hi < 0) {
        return -1;
    }
    r += 4;
    so_rune rn = (so_rune)hi;
    if (hi >= 0xDC00 && hi <= 0xDFFF) {
        return -1;  // lone low surrogate
    }
    if (hi >= 0xD800 && hi <= 0xDBFF) {
        if (r + 2 >= src.len || src.data[r + 1] != '\\' || src.data[r + 2] != 'u') {
            return -1;
        }
        int lo = hex4(src, r + 3);
        if (lo < 0xDC00 || lo > 0xDFFF) {
            return -1;
        }
        rn = 0x10000 + (((so_rune)(hi - 0xD800)) << 10) + (so_rune)(lo - 0xDC00);
        r += 6;
    }
    so_int n = utf8_encode_rune(so_slice(dst, *w, dst.len), rn);
    *w += n;
    return r;
}

// unescape decodes JSON escape sequences from src into dst (which may alias
// src, since unescaping never lengthens a string).
static bool unescape(so_bytes dst, so_bytes src, so_int* out_len) {
    so_int w = 0;
    so_int r = 0;
    while (r < src.len) {
        so_byte cur = src.data[r];
        if (cur != '\\') {
            dst.data[w++] = cur;
            r++;
            continue;
        }
        r++;  // consume backslash; scan_string guarantees a following byte
        cur = src.data[r];
        switch (cur) {
            case '"':
            case '\\':
            case '/':
                dst.data[w++] = cur;
                break;
            case 'b':
                dst.data[w++] = '\b';
                break;
            case 'f':
                dst.data[w++] = '\f';
                break;
            case 'n':
                dst.data[w++] = '\n';
                break;
            case 'r':
                dst.data[w++] = '\r';
                break;
            case 't':
                dst.data[w++] = '\t';
                break;
            case 'u': {
                so_int nr = unescape_u(dst, src, &w, r);
                if (nr < 0) {
                    return false;
                }
                r = nr;
                break;
            }
            default:
                return false;
        }
        r++;
    }
    *out_len = w;
    return true;
}

static so_bytes decoder_scratch(json_decoder* d, so_int n) {
    if (d->scr.len >= n) {
        return d->scr;
    }
    if (d->scr.data != NULL) {
        mem_delete_slice(d->b.a, d->scr);
        d->scr = (so_bytes){0};
    }
    d->scr = mem_make_slice(d->b.a, so_bytes, n, n);
    return d->scr;
}

static bool scan_string(json_decoder* d) {
    json__buf_advance(&d->b);  // opening quote
    json__buf_hold(&d->b);
    bool escaped = false;
    bool non_ascii = false;
    for (;;) {
        int cur = json__buf_peek(&d->b);
        if (cur < 0) {
            d->err = &json_err_syntax;
            return false;
        }
        if (cur == '"') {
            break;
        }
        if (cur < 0x20) {
            d->err = &json_err_syntax;  // unescaped control character
            return false;
        }
        if (cur == '\\') {
            escaped = true;
            json__buf_advance(&d->b);  // backslash
            if (json__buf_peek(&d->b) < 0) {
                d->err = &json_err_syntax;
                return false;
            }
            json__buf_advance(&d->b);  // escaped byte
            continue;
        }
        if (cur >= utf8_rune_self) {
            non_ascii = true;
        }
        json__buf_advance(&d->b);
    }
    so_bytes raw = json__buf_take(&d->b);
    json__buf_advance(&d->b);  // closing quote
    d->knd = json_kind_string;
    d->tok = raw;

    if (escaped) {
        so_bytes dst = json__buf_owned(&d->b) ? raw : decoder_scratch(d, raw.len);
        so_int n = 0;
        if (!unescape(dst, raw, &n)) {
            d->err = &json_err_value;
            return false;
        }
        d->tok = so_slice(dst, 0, n);
    }
    if (non_ascii && !utf8_valid(d->tok)) {
        d->err = &json_err_value;
        return false;
    }
    return true;
}

static bool scan_number(json_decoder* d) {
    json__buf_hold(&d->b);
    int cur = json__buf_peek(&d->b);
    if (cur == '-') {
        json__buf_advance(&d->b);
        cur = json__buf_peek(&d->b);
    }
    // Integer part.
    if (cur < '0' || cur > '9') {
        d->err = &json_err_syntax;
        return false;
    }
    if (cur == '0') {
        json__buf_advance(&d->b);
    } else {
        json__buf_advance(&d->b);
        for (;;) {
            cur = json__buf_peek(&d->b);
            if (cur < '0' || cur > '9') {
                break;
            }
            json__buf_advance(&d->b);
        }
    }
    // Fraction.
    cur = json__buf_peek(&d->b);
    if (cur == '.') {
        json__buf_advance(&d->b);
        cur = json__buf_peek(&d->b);
        if (cur < '0' || cur > '9') {
            d->err = &json_err_syntax;
            return false;
        }
        for (;;) {
            cur = json__buf_peek(&d->b);
            if (cur < '0' || cur > '9') {
                break;
            }
            json__buf_advance(&d->b);
        }
    }
    // Exponent.
    cur = json__buf_peek(&d->b);
    if (cur == 'e' || cur == 'E') {
        json__buf_advance(&d->b);
        cur = json__buf_peek(&d->b);
        if (cur == '+' || cur == '-') {
            json__buf_advance(&d->b);
            cur = json__buf_peek(&d->b);
        }
        if (cur < '0' || cur > '9') {
            d->err = &json_err_syntax;
            return false;
        }
        for (;;) {
            cur = json__buf_peek(&d->b);
            if (cur < '0' || cur > '9') {
                break;
            }
            json__buf_advance(&d->b);
        }
    }
    // A number has no closing delimiter, so check for a buffer error that may
    // have terminated a digit loop prematurely.
    so_error* berr = buf_err(d);
    if (berr != NULL) {
        d->err = berr;
        return false;
    }
    d->tok = json__buf_take(&d->b);
    d->knd = json_kind_number;
    return true;
}

static bool scan_literal(json_decoder* d, so_string lit, json_kind k) {
    json__buf_hold(&d->b);
    for (so_int i = 0; i < lit.len; i++) {
        if (json__buf_peek(&d->b) != (int)lit.data[i]) {
            d->err = &json_err_syntax;
            return false;
        }
        json__buf_advance(&d->b);
    }
    d->tok = json__buf_take(&d->b);
    d->knd = k;
    return true;
}

// --- Public API ---

json_decoder json_new_decoder(mem_allocator* a, io_reader r) {
    return json_new_decoder_with(a, r, (json_decoder_options){0});
}

json_decoder json_new_decoder_with(mem_allocator* a, io_reader r, json_decoder_options opts) {
    so_assert(a != NULL, "json_new_decoder_with: null allocator");
    so_assert(r.read != NULL, "json_new_decoder_with: null reader");
    so_assert(opts.buf_size >= 0, "json_new_decoder_with: negative buf_size");
    so_assert(opts.max_token_size >= 0, "json_new_decoder_with: negative max_token_size");
    json_decoder d = {
        .b = json__buf_stream(a, r, opts.buf_size, opts.max_token_size),
    };
    d.stack[0] = frame_top;
    return d;
}

json_decoder json_bytes_decoder(mem_allocator* a, so_bytes doc) {
    so_assert(a != NULL, "json_bytes_decoder: null allocator");
    json_decoder d = {
        .b = json__buf_fixed(a, doc),
    };
    d.stack[0] = frame_top;
    return d;
}

void json_decoder_free(json_decoder* d) {
    if (d->scr.data != NULL) {
        mem_delete_slice(d->b.a, d->scr);
        d->scr = (so_bytes){0};
    }
    json__buf_free(&d->b);
    d->tok = (so_bytes){0};
}

json_kind json_decoder_kind(const json_decoder* d) {
    return d->knd;
}

so_int json_decoder_depth(const json_decoder* d) {
    return d->depth;
}

so_error* json_decoder_err(const json_decoder* d) {
    so_error* berr = buf_err(d);
    if (berr != NULL) {
        return berr;
    }
    return d->err;
}

so_string json_decoder_str(json_decoder* d) {
    if (!expect_kind(d, json_kind_string)) {
        return (so_string){0};
    }
    return so_bytes_string(d->tok);
}

int64_t json_decoder_int(json_decoder* d) {
    if (!expect_kind(d, json_kind_number)) {
        return 0;
    }
    int64_t n = 0;
    if (strconv_parse_int(so_bytes_string(d->tok), 10, 64, &n) != NULL) {
        d->err = &json_err_value;
        return 0;
    }
    return n;
}

uint64_t json_decoder_uint(json_decoder* d) {
    if (!expect_kind(d, json_kind_number)) {
        return 0;
    }
    uint64_t n = 0;
    if (strconv_parse_uint(so_bytes_string(d->tok), 10, 64, &n) != NULL) {
        d->err = &json_err_value;
        return 0;
    }
    return n;
}

double json_decoder_float(json_decoder* d) {
    if (!expect_kind(d, json_kind_number)) {
        return 0.0;
    }
    double f = 0.0;
    if (strconv_parse_float(so_bytes_string(d->tok), 64, &f) != NULL) {
        d->err = &json_err_value;
        return 0.0;
    }
    return f;
}

bool json_decoder_bool(json_decoder* d) {
    if (!expect_kind(d, json_kind_bool)) {
        return false;
    }
    return d->tok.len == 4;  // "true" vs "false"
}

void json_decoder_skip(json_decoder* d) {
    so_int depth = 0;
    if (d->knd == json_kind_obj_beg || d->knd == json_kind_arr_beg) {
        depth = 1;
    }
    while (depth > 0 && json_decoder_next(d)) {
        if (d->knd == json_kind_obj_beg || d->knd == json_kind_arr_beg) {
            depth++;
        } else if (d->knd == json_kind_obj_end || d->knd == json_kind_arr_end) {
            depth--;
        }
    }
}

bool json_decoder_next(json_decoder* d) {
    if (json_decoder_err(d) != NULL) {
        return false;
    }
    skip_ws(d);
    int cur = json__buf_peek(&d->b);

    // After the root value, only trailing whitespace is allowed.
    if (d->depth == 0 && frame_count(d->stack[0]) > 0) {
        if (cur >= 0) {
            d->err = &json_err_syntax;
        }
        return false;
    }
    // Input ended before a complete root value (empty input or open container).
    if (cur < 0) {
        d->err = &json_err_syntax;
        return false;
    }
    if (!transition(d)) {
        return false;
    }

    cur = json__buf_peek(&d->b);
    if (cur < 0) {
        d->err = &json_err_syntax;
        return false;
    }

    switch (cur) {
        case '{':
            bump_count(d);
            if (!push_frame(d, frame_obj)) {
                return false;
            }
            set_container(d, json_kind_obj_beg);
            return true;
        case '}':
            if (frame_kind(d->stack[d->depth]) != frame_obj || frame_count(d->stack[d->depth]) == 1) {
                d->err = &json_err_syntax;
                return false;
            }
            pop_frame(d);
            set_container(d, json_kind_obj_end);
            return true;
        case '[':
            bump_count(d);
            if (!push_frame(d, frame_arr)) {
                return false;
            }
            set_container(d, json_kind_arr_beg);
            return true;
        case ']':
            if (frame_kind(d->stack[d->depth]) != frame_arr) {
                d->err = &json_err_syntax;
                return false;
            }
            pop_frame(d);
            set_container(d, json_kind_arr_end);
            return true;
        case '"':
            if (!scan_string(d)) {
                return false;
            }
            bump_count(d);
            return true;
        case 't':
            if (!scan_literal(d, so_str("true"), json_kind_bool)) {
                return false;
            }
            bump_count(d);
            return true;
        case 'f':
            if (!scan_literal(d, so_str("false"), json_kind_bool)) {
                return false;
            }
            bump_count(d);
            return true;
        case 'n':
            if (!scan_literal(d, so_str("null"), json_kind_null)) {
                return false;
            }
            bump_count(d);
            return true;
        default:
            if (cur == '-' || (cur >= '0' && cur <= '9')) {
                if (!scan_number(d)) {
                    return false;
                }
                bump_count(d);
                return true;
            }
            d->err = &json_err_syntax;
            return false;
    }
}
