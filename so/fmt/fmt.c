// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Formatted printing, ported from Go's fmt (format.go and print.go).
//
// Go formats into a growing buffer. Here a printer streams its output
// through a fixed buffer instead, so nothing is allocated. Formatters
// therefore never build padded values in memory: they compute the width
// of a value first, then write the padding and the value's parts.

#include "so/fmt/fmt.h"
#include "so/strconv/strconv.h"
#include "so/unicode/unicode.h"
#include "so/utf8/utf8.h"

static const char ldigits[] = "0123456789abcdefx";
static const char udigits[] = "0123456789ABCDEFX";

// max_num bounds widths, precisions and argument indexes,
// as Go's tooLarge does.
enum { max_num = 1000000 };

typedef enum out_kind {
    out_std,     // so_write_out
    out_writer,  // an io_writer
    out_buf,     // the caller's buffer, truncating
} out_kind;

typedef struct printer {
    // Output.
    out_kind out;
    io_writer w;
    so_bytes dst;  // out_buf only
    so_byte buf[256];
    so_int n;
    so_error* err;

    // Flags of the current verb.
    so_int wid;
    so_int prec;
    bool wid_present;
    bool prec_present;
    bool minus;
    bool plus;
    bool sharp;
    bool space;
    bool zero;

    // Printf state.
    bool reordered;     // an explicit argument index was used
    bool good_arg_num;  // the last argument index was valid
} printer;

// --- Output ---

static void flush(printer* p) {
    if (p->n == 0 || p->err != NULL) {
        p->n = 0;
        return;
    }
    so_int nw = 0;
    if (p->out == out_std) {
        nw = so_write_out(p->buf, p->n);
    } else {
        p->err = io_writer_write(p->w, (so_bytes){p->buf, p->n, so_countof(p->buf)}, &nw);
    }
    if (p->err == NULL && nw < p->n) {
        p->err = &io_err_short_write;
    }
    p->n = 0;
}

static void write_bytes(printer* p, const so_byte* b, so_int n) {
    if (p->out == out_buf) {
        so_int k = p->dst.cap - p->dst.len;
        if (n < k) {
            k = n;
        }
        if (k > 0) {
            memcpy(p->dst.data + p->dst.len, b, (size_t)k);
            p->dst.len += k;
        }
        return;
    }
    while (n > 0 && p->err == NULL) {
        if (p->n == so_countof(p->buf)) {
            flush(p);
        }
        so_int k = so_countof(p->buf) - p->n;
        if (n < k) {
            k = n;
        }
        memcpy(p->buf + p->n, b, (size_t)k);
        p->n += k;
        b += k;
        n -= k;
    }
}

static void write_string(printer* p, so_string s) {
    write_bytes(p, s.data, s.len);
}

static void write_cstr(printer* p, const char* s) {
    write_string(p, so_make_string(s));
}

static void write_byte(printer* p, so_byte c) {
    write_bytes(p, &c, 1);
}

static void write_rune(printer* p, so_rune r) {
    so_byte b[utf8_utf_max];
    so_int n = utf8_encode_rune(so_make_slice(so_bytes, b), r);
    write_bytes(p, b, n);
}

// write_repeat writes n copies of c.
static void write_repeat(printer* p, so_byte c, so_int n) {
    so_byte b[32];
    memset(b, c, sizeof(b));
    while (n > 0) {
        so_int k = n < so_countof(b) ? n : so_countof(b);
        write_bytes(p, b, k);
        n -= k;
    }
}

// --- Formatting (format.go) ---

static void clear_flags(printer* p) {
    p->wid = 0;
    p->prec = 0;
    p->wid_present = false;
    p->prec_present = false;
    p->minus = false;
    p->plus = false;
    p->sharp = false;
    p->space = false;
    p->zero = false;
}

// write_padding writes n padding bytes: zeros if requested, else spaces.
static void write_padding(printer* p, so_int n) {
    if (n <= 0) {
        return;
    }
    // Zero padding is allowed only to the left.
    write_repeat(p, p->zero && !p->minus ? '0' : ' ', n);
}

// pad_left writes the padding that goes before a value of n runes.
static void pad_left(printer* p, so_int n) {
    if (p->wid_present && p->wid != 0 && !p->minus) {
        write_padding(p, p->wid - n);
    }
}

// pad_right writes the padding that goes after a value of n runes.
static void pad_right(printer* p, so_int n) {
    if (p->wid_present && p->wid != 0 && p->minus) {
        write_padding(p, p->wid - n);
    }
}

// pad writes s, padded to the width.
static void pad(printer* p, so_string s) {
    so_int n = utf8_rune_count_in_string(s);
    pad_left(p, n);
    write_string(p, s);
    pad_right(p, n);
}

// fmt_bool formats a boolean.
static void fmt_boolean(printer* p, bool v) {
    pad(p, v ? so_str("true") : so_str("false"));
}

// fmt_unicode formats a code point as "U+0078", or with the sharp flag
// as "U+0078 'x'".
static void fmt_unicode(printer* p, uint64_t u) {
    // Precisions below 4 print 4 digits.
    so_int prec = 4;
    if (p->prec_present && p->prec > 4) {
        prec = p->prec;
    }
    so_rune r = (so_rune)u;
    bool quoted = false;
    if (p->sharp && u <= utf8_max_rune) {
        // A stand-in for Go's strconv.IsPrint: it also
        // accepts unassigned and format code points.
        quoted = utf8_rune_len(r) > 0 && !unicode_is_control(r) && (r == ' ' || !unicode_is_space(r));
    }

    so_byte digits[16];
    so_int i = so_countof(digits);
    do {
        digits[--i] = (so_byte)udigits[u & 0xF];
        u >>= 4;
    } while (u != 0);
    so_int nd = so_countof(digits) - i;
    so_int zeros = prec > nd ? prec - nd : 0;
    so_int width = 2 + zeros + nd + (quoted ? 4 : 0);

    bool zero = p->zero;
    p->zero = false;
    pad_left(p, width);
    write_cstr(p, "U+");
    write_repeat(p, '0', zeros);
    write_bytes(p, digits + i, nd);
    if (quoted) {
        write_cstr(p, " '");
        write_rune(p, r);
        write_byte(p, '\'');
    }
    pad_right(p, width);
    p->zero = zero;
}

// fmt_integer formats an unsigned integer, or a signed one stored in u.
static void fmt_integer(printer* p, uint64_t u, unsigned base, bool is_signed, so_rune verb,
                        const char* digits) {
    bool negative = is_signed && (int64_t)u < 0;
    if (negative) {
        u = -u;
    }

    // Two ways to ask for extra leading zero digits: %.3d or %03d.
    // If both are specified the zero flag is ignored and
    // padding with spaces is used instead.
    so_int prec = 0;
    if (p->prec_present) {
        prec = p->prec;
        // Precision of 0 and value of 0 means "print nothing" but padding.
        if (prec == 0 && u == 0) {
            bool zero = p->zero;
            p->zero = false;
            write_padding(p, p->wid);
            p->zero = zero;
            return;
        }
    } else if (p->zero && !p->minus && p->wid_present) {  // Zero padding is allowed only to the left.
        prec = p->wid;
        if (negative || p->plus || p->space) {
            prec--;  // leave room for sign
        }
    }

    // Format the digits right to left.
    so_byte num[64];
    so_int i = so_countof(num);
    do {
        num[--i] = (so_byte)digits[u % base];
        u /= base;
    } while (u != 0);
    so_int nd = so_countof(num) - i;
    so_int zeros = prec > nd ? prec - nd : 0;

    // Various prefixes: 0x, -, etc., also right to left.
    so_byte prefix[4];
    so_int j = so_countof(prefix);
    if (p->sharp) {
        switch (base) {
            case 2:
                prefix[--j] = 'b';
                prefix[--j] = '0';
                break;
            case 8:
                if (zeros == 0 && num[i] != '0') {
                    prefix[--j] = '0';
                }
                break;
            case 16:
                prefix[--j] = (so_byte)digits[16];
                prefix[--j] = '0';
                break;
        }
    }
    if (verb == 'O') {
        prefix[--j] = 'o';
        prefix[--j] = '0';
    }
    if (negative) {
        prefix[--j] = '-';
    } else if (p->plus) {
        prefix[--j] = '+';
    } else if (p->space) {
        prefix[--j] = ' ';
    }
    so_int np = so_countof(prefix) - j;
    so_int width = np + zeros + nd;

    // Left padding with zeros has already been handled like precision
    // earlier or the zero flag is ignored due to an explicit precision.
    bool zero = p->zero;
    p->zero = false;
    pad_left(p, width);
    write_bytes(p, prefix + j, np);
    write_repeat(p, '0', zeros);
    write_bytes(p, num + i, nd);
    pad_right(p, width);
    p->zero = zero;
}

// fmt_c formats an integer as a Unicode character.
// If the character is not valid Unicode, it prints '\ufffd'.
static void fmt_c(printer* p, uint64_t c) {
    so_rune r = c > utf8_max_rune ? utf8_rune_error : (so_rune)c;
    so_byte b[utf8_utf_max];
    so_int n = utf8_encode_rune(so_make_slice(so_bytes, b), r);
    pad(p, (so_string){b, n});
}

// truncate truncates s to the precision, if present, in runes.
static so_string truncate(printer* p, so_string s) {
    if (p->prec_present) {
        so_int n = p->prec;
        for (so_int i = 0; i < s.len;) {
            if (--n < 0) {
                return so_string_slice(s, 0, i);
            }
            so_int size = 0;
            utf8_decode_rune_in_string(so_string_slice(s, i, s.len), &size);
            i += size;
        }
    }
    return s;
}

// fmt_sx formats a string as a hexadecimal encoding of its bytes.
static void fmt_sx(printer* p, so_string s, const char* digits) {
    so_int length = s.len;
    // Set length to not process more bytes than the precision demands.
    if (p->prec_present && p->prec < length) {
        length = p->prec;
    }
    // Compute width of the encoding taking into account the sharp and
    // space flags.
    so_int width = 2 * length;
    if (width > 0) {
        if (p->space) {
            // Each element encoded by two hexadecimals will get a leading
            // 0x or 0X.
            if (p->sharp) {
                width *= 2;
            }
            // Elements will be separated by a space.
            width += length - 1;
        } else if (p->sharp) {
            // Only a leading 0x or 0X will be added for the whole string.
            width += 2;
        }
    } else {  // The string that should be encoded is empty.
        if (p->wid_present) {
            write_padding(p, p->wid);
        }
        return;
    }
    // Handle padding to the left.
    if (p->wid_present && p->wid > width && !p->minus) {
        write_padding(p, p->wid - width);
    }
    so_byte prefix[2] = {'0', (so_byte)digits[16]};
    if (p->sharp) {
        write_bytes(p, prefix, 2);
    }
    for (so_int i = 0; i < length; i++) {
        if (p->space && i > 0) {
            write_byte(p, ' ');
            if (p->sharp) {
                write_bytes(p, prefix, 2);
            }
        }
        so_byte c = s.data[i];
        so_byte hex[2] = {(so_byte)digits[c >> 4], (so_byte)digits[c & 0xF]};
        write_bytes(p, hex, 2);
    }
    // Handle padding to the right.
    if (p->wid_present && p->wid > width && p->minus) {
        write_padding(p, p->wid - width);
    }
}

// The exact expansion of a float64 is finite: at most 1074 decimal digits
// after the point (%f), 767 significant decimal digits (%e, %g) and 13
// hexadecimal digits after the point (%x). Every further digit is zero, so
// format_float formats with the precision clamped a bit above these limits and
// writes the remaining zeros itself, instead of buffering them.
enum {
    float_f_prec = 1100,
    float_e_prec = 800,
    float_x_prec = 16,
};

// is_exponent reports whether c starts the exponent of a float formatted
// with verb. Hexadecimal digits include 'e', so %x only has 'p'.
static bool is_exponent(so_byte c, char verb) {
    if (c == 'p' || c == 'P') {
        return true;
    }
    return (c == 'e' || c == 'E') && verb != 'x' && verb != 'X';
}

// format_float formats a float. The default precision for each verb is
// specified as the last argument; -1 means use the smallest number of
// digits necessary to represent the value uniquely.
static void format_float(printer* p, double v, char verb, so_int prec) {
    // Explicit precision in format specifier overrules default precision.
    if (p->prec_present) {
        prec = p->prec;
    }
    so_int limit = -1;
    switch (verb) {
        case 'f':
            limit = float_f_prec;
            break;
        case 'e':
        case 'E':
        case 'g':
        case 'G':
            limit = float_e_prec;
            break;
        case 'x':
        case 'X':
            limit = float_x_prec;
            break;
    }
    so_int fprec = prec;
    so_int zeros = 0;  // zeros to write between the digits and the exponent
    if (limit >= 0 && prec > limit) {
        fprec = limit;
        // %g removes trailing zeros, so it needs none back.
        if (verb != 'g' && verb != 'G') {
            zeros = prec - limit;
        }
    }

    // Format number, reserving space for leading + sign if needed.
    // The longest result is %f of a large number: sign, 309 integer digits,
    // a point and the fraction.
    so_byte buf[1 + 1 + 309 + 1 + float_f_prec];
    so_bytes b = strconv_append_float((so_bytes){buf, 1, so_countof(buf)}, v, verb, fprec, 64);
    so_byte* num = b.data;
    so_int n = b.len;
    if (num[1] == '-' || num[1] == '+') {
        num++;
        n--;
    } else {
        num[0] = '+';
    }
    // The space flag means to add a leading space instead of a "+" sign
    // unless the sign is explicitly asked for by the plus flag.
    if (p->space && num[0] == '+' && !p->plus) {
        num[0] = ' ';
    }
    // Special handling for infinities and NaN,
    // which don't look like a number so shouldn't be padded with zeros.
    if (num[1] == 'I' || num[1] == 'N') {
        bool zero = p->zero;
        p->zero = false;
        // Remove sign before NaN if not asked for.
        if (num[1] == 'N' && !p->space && !p->plus) {
            num++;
            n--;
        }
        pad(p, (so_string){num, n});
        p->zero = zero;
        return;
    }

    // The exponent, if any, starts at num[t].
    so_int t = 1;
    while (t < n && !is_exponent(num[t], verb)) {
        t++;
    }
    // The sharp flag forces printing a decimal point for non-binary formats
    // and retains trailing zeros, which we may need to restore.
    bool point = false;  // a decimal point to add
    if (p->sharp && verb != 'b') {
        so_int digits = 0;
        if (verb == 'g' || verb == 'G' || verb == 'x') {
            // If no precision is set explicitly use a precision of 6.
            digits = prec == -1 ? 6 : prec;
        }
        bool has_point = false;
        bool saw_nonzero = false;
        // Starting from i = 1 to skip the sign.
        for (so_int i = 1; i < t; i++) {
            if (num[i] == '.') {
                has_point = true;
                continue;
            }
            if (num[i] != '0') {
                saw_nonzero = true;
            }
            // Count significant digits after the first non-zero digit.
            if (saw_nonzero) {
                digits--;
            }
        }
        if (saw_nonzero) {
            digits -= zeros;  // the zeros not formatted are digits too
        }
        if (!has_point) {
            // Leading digit 0 should contribute once to digits.
            if (t == 2 && num[1] == '0') {
                digits--;
            }
            point = true;
        }
        if (digits > 0) {
            zeros += digits;
        }
    }

    // We want a sign if asked for and if the sign is not positive.
    so_int skip = p->plus || num[0] != '+' ? 0 : 1;
    so_int width = n - skip + (point ? 1 : 0) + zeros;
    if (skip == 0 && p->zero && !p->minus && p->wid_present && p->wid > width) {
        // If we're zero padding to the left we want the sign before the
        // leading zeros. Achieve this by writing the sign out and then
        // padding the unsigned number.
        write_byte(p, num[0]);
        write_padding(p, p->wid - width);
        skip = 1;
    } else {
        pad_left(p, width);
    }
    write_bytes(p, num + skip, t - skip);
    if (point) {
        write_byte(p, '.');
    }
    write_repeat(p, '0', zeros);
    write_bytes(p, num + t, n - t);
    pad_right(p, width);
}

// --- Printing (print.go) ---

static void print_arg(printer* p, fmt_arg arg, so_rune verb);

static const char* kind_name(fmt_kind k) {
    switch (k) {
        case fmt_kind_int:
            return "int";
        case fmt_kind_uint:
            return "uint";
        case fmt_kind_float:
            return "float64";
        case fmt_kind_string:
            return "string";
        case fmt_kind_bool:
            return "bool";
        case fmt_kind_ptr:
            return "pointer";
        case fmt_kind_error:
            return "error";
    }
    so_panic("fmt: invalid argument kind");
}

// is_nil reports whether arg is a NULL error, which Go would see as a
// nil interface.
static bool is_nil(fmt_arg arg) {
    return arg.kind == fmt_kind_error && arg.e == NULL;
}

// write_arg writes "kind=value", or "<nil>" for a NULL error.
static void write_arg(printer* p, fmt_arg arg) {
    if (is_nil(arg)) {
        write_cstr(p, "<nil>");
        return;
    }
    write_cstr(p, kind_name(arg.kind));
    write_byte(p, '=');
    print_arg(p, arg, 'v');
}

// bad_verb writes "%!verb(kind=value)", with the value formatted by %v
// under the current flags.
static void bad_verb(printer* p, fmt_arg arg, so_rune verb) {
    write_cstr(p, "%!");
    write_rune(p, verb);
    write_byte(p, '(');
    write_arg(p, arg);
    write_byte(p, ')');
}

static void fmt_int_verb(printer* p, fmt_arg arg, uint64_t v, bool is_signed, so_rune verb) {
    switch (verb) {
        case 'v':
        case 'd':
            fmt_integer(p, v, 10, is_signed, verb, ldigits);
            break;
        case 'b':
            fmt_integer(p, v, 2, is_signed, verb, ldigits);
            break;
        case 'o':
        case 'O':
            fmt_integer(p, v, 8, is_signed, verb, ldigits);
            break;
        case 'x':
            fmt_integer(p, v, 16, is_signed, verb, ldigits);
            break;
        case 'X':
            fmt_integer(p, v, 16, is_signed, verb, udigits);
            break;
        case 'c':
            fmt_c(p, v);
            break;
        case 'U':
            fmt_unicode(p, v);
            break;
        default:
            bad_verb(p, arg, verb);
    }
}

static void fmt_float_verb(printer* p, fmt_arg arg, so_rune verb) {
    switch (verb) {
        case 'v':
            format_float(p, arg.f, 'g', -1);
            break;
        case 'b':
        case 'g':
        case 'G':
        case 'x':
        case 'X':
            format_float(p, arg.f, (char)verb, -1);
            break;
        case 'f':
        case 'e':
        case 'E':
            format_float(p, arg.f, (char)verb, 6);
            break;
        case 'F':
            format_float(p, arg.f, 'f', 6);
            break;
        default:
            bad_verb(p, arg, verb);
    }
}

static void fmt_string(printer* p, fmt_arg arg, so_string s, so_rune verb) {
    switch (verb) {
        case 'v':
        case 's':
            pad(p, truncate(p, s));
            break;
        case 'x':
            fmt_sx(p, s, ldigits);
            break;
        case 'X':
            fmt_sx(p, s, udigits);
            break;
        default:
            bad_verb(p, arg, verb);
    }
}

// fmt_0x64 formats a uint64 in hexadecimal, prefixed with 0x or not.
static void fmt_0x64(printer* p, uint64_t v, bool leading0x) {
    bool sharp = p->sharp;
    p->sharp = leading0x;
    fmt_integer(p, v, 16, false, 'v', ldigits);
    p->sharp = sharp;
}

static void fmt_pointer(printer* p, fmt_arg arg, so_rune verb) {
    uint64_t u = (uint64_t)(uintptr_t)arg.p;
    switch (verb) {
        case 'v':
            if (u == 0) {
                pad(p, so_str("<nil>"));
            } else {
                fmt_0x64(p, u, !p->sharp);
            }
            break;
        case 'p':
            fmt_0x64(p, u, !p->sharp);
            break;
        case 'b':
        case 'o':
        case 'd':
        case 'x':
        case 'X':
            fmt_int_verb(p, arg, u, false, verb);
            break;
        default:
            bad_verb(p, arg, verb);
    }
}

static void print_arg(printer* p, fmt_arg arg, so_rune verb) {
    if (is_nil(arg)) {
        if (verb == 'v') {
            pad(p, so_str("<nil>"));
        } else {
            bad_verb(p, arg, verb);
        }
        return;
    }
    if (verb == 'p') {
        if (arg.kind == fmt_kind_ptr) {
            fmt_pointer(p, arg, verb);
        } else {
            bad_verb(p, arg, verb);
        }
        return;
    }
    switch (arg.kind) {
        case fmt_kind_int:
            fmt_int_verb(p, arg, (uint64_t)arg.i, true, verb);
            break;
        case fmt_kind_uint:
            fmt_int_verb(p, arg, arg.u, false, verb);
            break;
        case fmt_kind_float:
            fmt_float_verb(p, arg, verb);
            break;
        case fmt_kind_string:
            fmt_string(p, arg, arg.s, verb);
            break;
        case fmt_kind_bool:
            if (verb == 't' || verb == 'v') {
                fmt_boolean(p, arg.b);
            } else {
                bad_verb(p, arg, verb);
            }
            break;
        case fmt_kind_ptr:
            fmt_pointer(p, arg, verb);
            break;
        case fmt_kind_error:
            fmt_string(p, arg, so_make_string(arg.e->msg), verb);
            break;
        default:
            so_panic("fmt: invalid argument kind");
    }
}

// parse_num converts ASCII digits at s[*i:end] to an integer, advancing *i
// past them. On overflow it reports no number and sets *i to end.
static bool parse_num(const char* s, so_int* i, so_int end, so_int* num) {
    *num = 0;
    bool isnum = false;
    for (; *i < end && '0' <= s[*i] && s[*i] <= '9'; (*i)++) {
        if (*num > max_num) {
            *num = 0;
            *i = end;
            return false;  // Overflow; crazy long number most likely.
        }
        *num = *num * 10 + (s[*i] - '0');
        isnum = true;
    }
    return isnum;
}

// int_from_arg gets args[*arg_num] as a width or precision, advancing
// *arg_num if it exists.
static bool int_from_arg(fmt_args args, so_int* arg_num, so_int* num) {
    *num = 0;
    if (*arg_num >= args.len) {
        return false;
    }
    fmt_arg arg = args.data[*arg_num];
    (*arg_num)++;
    bool is_int = false;
    if (arg.kind == fmt_kind_int && arg.i >= -max_num && arg.i <= max_num) {
        *num = (so_int)arg.i;
        is_int = true;
    } else if (arg.kind == fmt_kind_uint && arg.u <= max_num) {
        *num = (so_int)arg.u;
        is_int = true;
    }
    return is_int;
}

// arg_number parses an explicit argument index "[n]" at format[*i:end].
// If there is one, it advances *i past it and, if the index is valid,
// sets *arg_num to it. It reports whether an index was parsed.
static bool arg_number(printer* p, const char* format, so_int* i, so_int end, so_int* arg_num,
                       so_int num_args) {
    if (*i >= end || format[*i] != '[') {
        return false;
    }
    p->reordered = true;
    // There must be at least 3 bytes: [n].
    if (end - *i < 3) {
        (*i)++;
        p->good_arg_num = false;
        return false;
    }
    // Find closing bracket.
    for (so_int j = *i + 1; j < end; j++) {
        if (format[j] == ']') {
            so_int k = *i + 1;
            so_int index = 0;
            bool ok = parse_num(format, &k, j, &index);
            *i = j + 1;
            if (!ok || k != j) {
                p->good_arg_num = false;
                return false;
            }
            index--;  // arg numbers are one-indexed
            if (index >= 0 && index < num_args) {
                *arg_num = index;
            } else {
                p->good_arg_num = false;
            }
            return true;
        }
    }
    (*i)++;
    p->good_arg_num = false;
    return false;
}

static void do_printf(printer* p, const char* format, fmt_args args) {
    so_int end = so_make_string(format).len;
    so_int arg_num = 0;        // we process one argument per non-trivial format
    bool after_index = false;  // previous item in format was an index like [3].
    p->reordered = false;
    for (so_int i = 0; i < end;) {
        p->good_arg_num = true;
        so_int lasti = i;
        while (i < end && format[i] != '%') {
            i++;
        }
        if (i > lasti) {
            write_bytes(p, (const so_byte*)format + lasti, i - lasti);
        }
        if (i >= end) {
            break;  // done processing format string
        }

        // Process one verb.
        i++;

        // Do we have flags?
        clear_flags(p);
        for (bool flags = true; flags && i < end; i++) {
            switch (format[i]) {
                case '#':
                    p->sharp = true;
                    break;
                case '0':
                    p->zero = true;
                    break;
                case '+':
                    p->plus = true;
                    break;
                case '-':
                    p->minus = true;
                    break;
                case ' ':
                    p->space = true;
                    break;
                default:
                    flags = false;
                    i--;  // undo the loop's increment
            }
        }

        // Do we have an explicit argument index?
        after_index = arg_number(p, format, &i, end, &arg_num, args.len);

        // Do we have width?
        if (i < end && format[i] == '*') {
            i++;
            p->wid_present = int_from_arg(args, &arg_num, &p->wid);
            if (!p->wid_present) {
                write_cstr(p, "%!(BADWIDTH)");
            }
            // We have a negative width, so take its value and ensure
            // that the minus flag is set.
            if (p->wid < 0) {
                p->wid = -p->wid;
                p->minus = true;
                p->zero = false;  // Do not pad with zeros to the right.
            }
            after_index = false;
        } else {
            p->wid_present = parse_num(format, &i, end, &p->wid);
            if (after_index && p->wid_present) {  // "%[3]2d"
                p->good_arg_num = false;
            }
        }

        // Do we have precision?
        if (i + 1 < end && format[i] == '.') {
            i++;
            if (after_index) {  // "%[3].2d"
                p->good_arg_num = false;
            }
            after_index = arg_number(p, format, &i, end, &arg_num, args.len);
            if (i < end && format[i] == '*') {
                i++;
                p->prec_present = int_from_arg(args, &arg_num, &p->prec);
                // Negative precision arguments don't make sense.
                if (p->prec < 0) {
                    p->prec = 0;
                    p->prec_present = false;
                }
                if (!p->prec_present) {
                    write_cstr(p, "%!(BADPREC)");
                }
                after_index = false;
            } else {
                p->prec_present = parse_num(format, &i, end, &p->prec);
                if (!p->prec_present) {
                    p->prec = 0;
                    p->prec_present = true;
                }
            }
        }

        if (!after_index) {
            after_index = arg_number(p, format, &i, end, &arg_num, args.len);
        }

        if (i >= end) {
            write_cstr(p, "%!(NOVERB)");
            break;
        }

        so_int size = 0;
        so_rune verb = utf8_decode_rune_in_string(
            (so_string){(const so_byte*)format + i, end - i}, &size);
        i += size;

        if (verb == '%') {
            // Percent does not absorb operands and ignores width and
            // precision.
            write_byte(p, '%');
        } else if (!p->good_arg_num) {
            write_cstr(p, "%!");
            write_rune(p, verb);
            write_cstr(p, "(BADINDEX)");
        } else if (arg_num >= args.len) {
            // No argument left over to print for the current verb.
            write_cstr(p, "%!");
            write_rune(p, verb);
            write_cstr(p, "(MISSING)");
        } else {
            if (verb == 'v') {
                // Go syntax (%#v) is not supported, and the plus flag
                // means struct field names, which don't apply.
                p->sharp = false;
                p->plus = false;
            }
            print_arg(p, args.data[arg_num], verb);
            arg_num++;
        }
    }

    // Check for extra arguments unless the call accessed the arguments
    // out of order, in which case it's too expensive to detect if they've
    // all been used and arguably OK if they're not.
    if (!p->reordered && arg_num < args.len) {
        clear_flags(p);
        write_cstr(p, "%!(EXTRA ");
        for (so_int k = arg_num; k < args.len; k++) {
            if (k > arg_num) {
                write_cstr(p, ", ");
            }
            write_arg(p, args.data[k]);
        }
        write_byte(p, ')');
    }
}

// --- API ---

// do_print formats each argument with %v, adding a space between two
// arguments when neither is a string.
static void do_print(printer* p, fmt_args args) {
    bool prev_string = false;
    for (so_int i = 0; i < args.len; i++) {
        fmt_arg arg = args.data[i];
        bool is_string = arg.kind == fmt_kind_string;
        if (i > 0 && !is_string && !prev_string) {
            write_byte(p, ' ');
        }
        print_arg(p, arg, 'v');
        prev_string = is_string;
    }
}

// do_println formats each argument with %v, always adding a space between
// arguments and a newline at the end.
static void do_println(printer* p, fmt_args args) {
    for (so_int i = 0; i < args.len; i++) {
        if (i > 0) {
            write_byte(p, ' ');
        }
        print_arg(p, args.data[i], 'v');
    }
    write_byte(p, '\n');
}

so_error* fmt_vprint(fmt_args args) {
    printer p = {.out = out_std};
    do_print(&p, args);
    flush(&p);
    return p.err;
}

so_error* fmt_vfprint(io_writer w, fmt_args args) {
    printer p = {.out = out_writer, .w = w};
    do_print(&p, args);
    flush(&p);
    return p.err;
}

so_string fmt_vsprint(so_bytes buf, fmt_args args) {
    printer p = {.out = out_buf, .dst = {buf.data, 0, buf.cap}};
    do_print(&p, args);
    return (so_string){p.dst.data, p.dst.len};
}

so_error* fmt_vprintln(fmt_args args) {
    printer p = {.out = out_std};
    do_println(&p, args);
    flush(&p);
    return p.err;
}

so_error* fmt_vfprintln(io_writer w, fmt_args args) {
    printer p = {.out = out_writer, .w = w};
    do_println(&p, args);
    flush(&p);
    return p.err;
}

so_string fmt_vsprintln(so_bytes buf, fmt_args args) {
    printer p = {.out = out_buf, .dst = {buf.data, 0, buf.cap}};
    do_println(&p, args);
    return (so_string){p.dst.data, p.dst.len};
}

so_error* fmt_vprintf(const char* format, fmt_args args) {
    printer p = {.out = out_std};
    do_printf(&p, format, args);
    flush(&p);
    return p.err;
}

so_error* fmt_vfprintf(io_writer w, const char* format, fmt_args args) {
    printer p = {.out = out_writer, .w = w};
    do_printf(&p, format, args);
    flush(&p);
    return p.err;
}

so_string fmt_vsprintf(so_bytes buf, const char* format, fmt_args args) {
    printer p = {.out = out_buf, .dst = {buf.data, 0, buf.cap}};
    do_printf(&p, format, args);
    return (so_string){p.dst.data, p.dst.len};
}
