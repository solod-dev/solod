#include "so/json/json.h"
#include "so/strconv/strconv.h"
#include "so/utf8/utf8.h"

// Each nesting entry packs is_obj (0x10) and token count parity state (0/1/2).
enum {
    enc_obj_flag = 0x10,
    enc_count_mask = 0x0F,
};

static const char hex_digits[] = "0123456789abcdef";

static bool is_finite(double f) {
    uint64_t bits = 0;
    memcpy(&bits, &f, sizeof(bits));
    return ((bits >> 52) & 0x7ff) != 0x7ff;
}

static void enc_drain(json_encoder* e) {
    if (e->out_n == 0) {
        return;
    }
    so_int n = 0;
    so_bytes p = {e->out_buf, e->out_n, e->out_n};
    so_error* err = io_writer_write(e->w, p, &n);
    if (n < e->out_n && err == NULL) {
        err = &io_err_short_write;
    }
    e->out_n = 0;
    if (err != NULL && e->err == NULL) {
        e->err = err;
    }
}

static void enc_write_byte(json_encoder* e, so_byte c) {
    if (e->err != NULL) {
        return;
    }
    so_int cap = so_countof(e->out_buf);
    if (e->out_n == cap) {
        enc_drain(e);
        if (e->err != NULL) {
            return;
        }
    }
    e->out_buf[e->out_n++] = c;
}

static void enc_write(json_encoder* e, so_string s) {
    if (e->err != NULL || s.len == 0) {
        return;
    }
    so_int cap = so_countof(e->out_buf);
    if (e->out_n + s.len <= cap) {
        memcpy(e->out_buf + e->out_n, s.data, (size_t)s.len);
        e->out_n += s.len;
        return;
    }
    so_int off = 0;
    while (e->err == NULL && off < s.len) {
        if (e->out_n == cap) {
            enc_drain(e);
            continue;
        }
        so_int space = cap - e->out_n;
        so_int rem = s.len - off;
        so_int n = rem < space ? rem : space;
        memcpy(e->out_buf + e->out_n, s.data + off, (size_t)n);
        e->out_n += n;
        off += n;
    }
}

static bool allow_token(json_encoder* e) {
    if (e->err != NULL) {
        return false;
    }
    if (e->depth == 0 && e->has_root) {
        e->err = &json_err_syntax;
        return false;
    }
    return true;
}

static bool allow_value(json_encoder* e) {
    if (!allow_token(e)) {
        return false;
    }
    if (e->depth > 0) {
        uint8_t top = e->stack[e->depth - 1];
        bool is_obj = (top & enc_obj_flag) != 0;
        uint8_t cnt = (uint8_t)(top & enc_count_mask);
        if (is_obj && cnt != 1) {
            e->err = &json_err_syntax;  // object key must be a string
            return false;
        }
    }
    return true;
}

static bool allow_nest(json_encoder* e) {
    if (e->depth >= json_max_depth) {
        e->err = &json_err_depth;
        return false;
    }
    return true;
}

static void write_indent(json_encoder* e) {
    enc_write_byte(e, '\n');
    for (so_int i = 0; i < e->depth; i++) {
        enc_write(e, e->indent);
    }
}

static void write_sep(json_encoder* e) {
    if (e->depth == 0) {
        e->has_root = true;
        return;
    }
    uint8_t top = e->stack[e->depth - 1];
    bool is_obj = (top & enc_obj_flag) != 0;
    uint8_t cnt = (uint8_t)(top & enc_count_mask);
    uint8_t next = (cnt == 1) ? 2 : 1;
    e->stack[e->depth - 1] = (uint8_t)((top & enc_obj_flag) | next);
    if (cnt == 0) {
        if (e->indent.len > 0) {
            write_indent(e);
        }
        return;
    }
    if (is_obj && cnt == 1) {
        if (e->indent.len > 0) {
            enc_write(e, so_str(": "));
        } else {
            enc_write_byte(e, ':');
        }
    } else {
        enc_write_byte(e, ',');
        if (e->indent.len > 0) {
            write_indent(e);
        }
    }
}

static void push_frame(json_encoder* e, bool is_obj) {
    e->stack[e->depth++] = is_obj ? enc_obj_flag : 0;
}

static void pop_frame(json_encoder* e) {
    if (e->depth > 0) {
        e->depth--;
    }
}

// need_esc_valid_utf scans s once, returning false if s is not valid UTF-8,
// and setting *needs_esc to true if any byte requires JSON escaping.
static bool need_esc_valid_utf(so_string s, bool* needs_esc) {
    bool esc = false;
    so_int i = 0;
    while (i < s.len) {
        so_byte c = s.data[i];
        if (c < utf8_rune_self) {
            if (c == '"' || c == '\\' || c < 0x20) {
                esc = true;
            }
            i++;
            continue;
        }
        so_int size = 0;
        utf8_decode_rune_in_string(so_string_slice(s, i, s.len), &size);
        if (size <= 1) {
            return false;
        }
        i += size;
    }
    *needs_esc = esc;
    return true;
}

static void write_u(json_encoder* e, so_byte c) {
    so_byte b[6] = {
        '\\',
        'u',
        '0',
        '0',
        (so_byte)hex_digits[c >> 4],
        (so_byte)hex_digits[c & 0x0f],
    };
    enc_write(e, (so_string){b, 6});
}

static void write_escaped(json_encoder* e, so_string s) {
    so_int start = 0;
    for (so_int i = 0; i < s.len; i++) {
        so_byte c = s.data[i];
        if (c >= utf8_rune_self || (c != '"' && c != '\\' && c >= 0x20)) {
            continue;
        }
        if (start < i) {
            enc_write(e, so_string_slice(s, start, i));
        }
        switch (c) {
            case '"':
                enc_write(e, so_str("\\\""));
                break;
            case '\\':
                enc_write(e, so_str("\\\\"));
                break;
            case '\n':
                enc_write(e, so_str("\\n"));
                break;
            case '\r':
                enc_write(e, so_str("\\r"));
                break;
            case '\t':
                enc_write(e, so_str("\\t"));
                break;
            case '\b':
                enc_write(e, so_str("\\b"));
                break;
            case '\f':
                enc_write(e, so_str("\\f"));
                break;
            default:
                write_u(e, c);
                break;
        }
        start = i + 1;
    }
    if (start < s.len) {
        enc_write(e, so_string_slice(s, start, s.len));
    }
}

// --- Public API ---

json_encoder json_new_encoder(io_writer w) {
    so_assert(w.write != NULL, "json_new_encoder: null writer");
    return (json_encoder){.w = w};
}

json_encoder json_new_encoder_indent(io_writer w, so_string indent) {
    so_assert(w.write != NULL, "json_new_encoder_indent: null writer");
#if !defined(SO_NO_ASSERT)
    for (so_int i = 0; i < indent.len; i++) {
        so_byte c = indent.data[i];
        so_assert(c == ' ' || c == '\t', "json_new_encoder_indent: indent must be spaces or tabs");
    }
#endif
    return (json_encoder){.w = w, .indent = indent};
}

void json_encoder_begin_object(json_encoder* e) {
    if (!allow_value(e) || !allow_nest(e)) {
        return;
    }
    write_sep(e);
    enc_write_byte(e, '{');
    push_frame(e, true);
}

void json_encoder_end_object(json_encoder* e) {
    if (e->err != NULL) {
        return;
    }
    if (e->depth == 0) {
        e->err = &json_err_syntax;
        return;
    }
    uint8_t top = e->stack[e->depth - 1];
    if ((top & enc_obj_flag) == 0 || (top & enc_count_mask) == 1) {
        e->err = &json_err_syntax;  // no open object, or key without value
        return;
    }
    bool non_empty = (top & enc_count_mask) != 0;
    pop_frame(e);
    if (non_empty && e->indent.len > 0) {
        write_indent(e);
    }
    enc_write_byte(e, '}');
}

void json_encoder_begin_array(json_encoder* e) {
    if (!allow_value(e) || !allow_nest(e)) {
        return;
    }
    write_sep(e);
    enc_write_byte(e, '[');
    push_frame(e, false);
}

void json_encoder_end_array(json_encoder* e) {
    if (e->err != NULL) {
        return;
    }
    if (e->depth == 0) {
        e->err = &json_err_syntax;
        return;
    }
    uint8_t top = e->stack[e->depth - 1];
    if ((top & enc_obj_flag) != 0) {
        e->err = &json_err_syntax;
        return;
    }
    bool non_empty = (top & enc_count_mask) != 0;
    pop_frame(e);
    if (non_empty && e->indent.len > 0) {
        write_indent(e);
    }
    enc_write_byte(e, ']');
}

void json_encoder_str(json_encoder* e, so_string s) {
    if (!allow_token(e)) {
        return;
    }
    bool esc = false;
    if (!need_esc_valid_utf(s, &esc)) {
        e->err = &json_err_value;
        return;
    }
    write_sep(e);
    enc_write_byte(e, '"');
    if (esc) {
        write_escaped(e, s);
    } else {
        enc_write(e, s);
    }
    enc_write_byte(e, '"');
}

void json_encoder_cstr(json_encoder* e, const char* s) {
    so_assert(s != NULL, "json_encoder_cstr: null string");
    json_encoder_str(e, so_make_string(s));
}

void json_encoder_int(json_encoder* e, int64_t n) {
    if (!allow_value(e)) {
        return;
    }
    write_sep(e);
    so_byte buf[32];
    enc_write(e, strconv_format_int(so_make_slice(so_bytes, buf), n, 10));
}

void json_encoder_uint(json_encoder* e, uint64_t n) {
    if (!allow_value(e)) {
        return;
    }
    write_sep(e);
    so_byte buf[32];
    enc_write(e, strconv_format_uint(so_make_slice(so_bytes, buf), n, 10));
}

void json_encoder_float(json_encoder* e, double f) {
    if (!allow_value(e)) {
        return;
    }
    if (!is_finite(f)) {
        e->err = &json_err_non_finite;
        return;
    }
    write_sep(e);
    so_byte buf[32];
    enc_write(e, strconv_format_float(so_make_slice(so_bytes, buf), f, 'g', -1, 64));
}

void json_encoder_bool(json_encoder* e, bool b) {
    if (!allow_value(e)) {
        return;
    }
    write_sep(e);
    enc_write(e, b ? so_str("true") : so_str("false"));
}

void json_encoder_null(json_encoder* e) {
    if (!allow_value(e)) {
        return;
    }
    write_sep(e);
    enc_write(e, so_str("null"));
}

void json_encoder_flush(json_encoder* e) {
    enc_drain(e);
    if (e->err == NULL && (e->depth != 0 || !e->has_root)) {
        e->err = &json_err_syntax;
    }
}

so_error* json_encoder_err(const json_encoder* e) {
    return e->err;
}
