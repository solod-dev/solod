// Package json implements a small, streaming JSON reader and writer.
//
// This package exposes a token-level API: a json_decoder that pulls one
// validated token at a time, and a json_encoder that writes tokens to an
// io_writer while inserting commas and colons automatically.
//
// The decoder reads either a stream pulled from an io_reader (json_new_decoder,
// json_new_decoder_with) or a complete in-memory document (json_bytes_decoder).
// The token API is the same for both. Call json_decoder_free when done.
//
// The encoder buffers its output without allocating heap memory; call
// json_encoder_flush once the root value is complete.
//
// Both the decoder and encoder enforce RFC 8259 syntax and valid UTF-8 strings,
// and handle a single root JSON value per document.
#pragma once

#include "so/builtin/builtin.h"
#include "so/io/io.h"
#include "so/mem/mem.h"

// --- Constants ---

enum {
    // json_max_depth is the deepest nesting of objects and arrays accepted by
    // json_encoder and json_decoder. Going deeper yields json_err_depth.
    json_max_depth = 128,

    // json_max_token_size is the largest single token (a string or number) a
    // streaming decoder holds by default. A larger one yields json_err_too_long;
    // use json_new_decoder_with to raise or lower the limit.
    json_max_token_size = 64 * 1024,
};

// --- Errors ---

// json_err_depth reports nesting deeper than json_max_depth.
extern so_error json_err_depth;

// json_err_kind reports a typed getter called on the wrong token kind.
extern so_error json_err_kind;

// json_err_non_finite reports an attempt to encode NaN or infinity.
extern so_error json_err_non_finite;

// json_err_syntax reports malformed JSON or an invalid token sequence.
extern so_error json_err_syntax;

// json_err_too_long reports a streaming token larger than max_token_size.
extern so_error json_err_too_long;

// json_err_value reports an invalid escape, non-UTF-8 string, or out-of-range number.
extern so_error json_err_value;

// --- Token kinds ---

// json_kind describes the type of the current JSON token.
typedef uint8_t json_kind;

enum {
    json_kind_invalid = 0,
    json_kind_null = 'n',
    json_kind_bool = 'b',
    json_kind_number = '0',
    json_kind_string = '"',
    json_kind_obj_beg = '{',
    json_kind_obj_end = '}',
    json_kind_arr_beg = '[',
    json_kind_arr_end = ']',
};

// --- Decoder ---

// json_decoder_options configures the buffer a streaming json_decoder uses.
// The zero value is the default: a buffer that starts at 4096 bytes and grows
// on demand up to json_max_token_size.
typedef struct json_decoder_options {
    // buf_size is the initial size of the buffer in bytes (0 -> 4096).
    so_int buf_size;

    // max_token_size is the largest token the decoder will hold in bytes
    // (0 -> json_max_token_size). The effective limit is
    // max(buf_size, max_token_size).
    so_int max_token_size;
} json_decoder_options;

// json__buf is the internal byte source used by json_decoder.
// All fields are private.
typedef struct json__buf {
    mem_allocator* a;
    io_reader r;  // r.read == NULL in fixed (bytes) mode
    so_bytes buf;
    so_int cur;
    so_int end;
    so_int mark;
    so_int min_size;
    so_int max_size;
    bool holding;
    so_error* err;
} json__buf;

// json_decoder walks the tokens of a JSON document, validating the grammar as
// it goes. Call json_decoder_next to advance, json_decoder_kind to inspect the
// current token, and the typed getters to read its value.
//
// Each getter requires a matching token kind; calling one on another kind sets
// json_err_kind and returns a zero value. Once an error is set, it is sticky:
// subsequent calls to json_decoder_next return false and getters return zero.
//
// All fields are private.
typedef struct json_decoder {
    json__buf b;
    json_kind knd;
    so_bytes tok;
    so_bytes scr;
    uint8_t stack[json_max_depth + 1];
    so_int depth;
    so_error* err;
} json_decoder;

// json_new_decoder returns a decoder that streams JSON from r using a for its
// internal buffer, with default options. Call json_decoder_free when done.
json_decoder json_new_decoder(mem_allocator* a, io_reader r);

// json_new_decoder_with is like json_new_decoder, with the buffer configured
// by opts. Call json_decoder_free when done.
json_decoder json_new_decoder_with(mem_allocator* a, io_reader r, json_decoder_options opts);

// json_bytes_decoder returns a decoder over a complete in-memory JSON document.
// doc is never modified and must remain valid while decoding. No memory is
// allocated unless the document contains escaped strings, in which case a
// single reusable scratch buffer is allocated from a. Call json_decoder_free
// when done.
json_decoder json_bytes_decoder(mem_allocator* a, so_bytes doc);

// json_decoder_free releases all memory allocated by d. Safe to call more than once.
void json_decoder_free(json_decoder* d);

// json_decoder_next advances to the next token and reports whether one was
// found. It returns false on the first error (see json_decoder_err) or once
// the single root value has been consumed.
bool json_decoder_next(json_decoder* d);

// json_decoder_skip consumes the current value. For an object or array opening
// token it advances to the matching closing token.
void json_decoder_skip(json_decoder* d);

// json_decoder_kind returns the kind of the current token.
json_kind json_decoder_kind(const json_decoder* d);

// json_decoder_depth returns the current nesting depth (0 at the top level).
so_int json_decoder_depth(const json_decoder* d);

// json_decoder_err returns the first error encountered, or NULL.
// A read error or json_err_too_long outranks json_err_syntax.
so_error* json_decoder_err(const json_decoder* d);

// json_decoder_str returns the current string or object key. The result is a
// view valid only until the next call to json_decoder_next.
// Sets json_err_kind and returns an empty string if the token is not a string.
so_string json_decoder_str(json_decoder* d);

// json_decoder_int parses the current number token as an int64_t.
// Sets json_err_kind if not a number, or json_err_value if not an int64_t.
int64_t json_decoder_int(json_decoder* d);

// json_decoder_uint parses the current number token as a uint64_t.
// Sets json_err_kind if not a number, or json_err_value if negative or out of range.
uint64_t json_decoder_uint(json_decoder* d);

// json_decoder_float parses the current number token as a double.
// Sets json_err_kind if not a number, or json_err_value if out of range.
double json_decoder_float(json_decoder* d);

// json_decoder_bool returns the current boolean value.
// Sets json_err_kind and returns false if the token is not a boolean.
bool json_decoder_bool(json_decoder* d);

// --- Encoder ---

// json_encoder writes JSON tokens to an io_writer, inserting commas and colons
// automatically. Inside an object, tokens alternate key (string) and value.
//
// Invalid sequences, non-UTF-8 strings, non-finite floats, or write failures
// set a sticky error (see json_encoder_err), after which nothing more is
// written. The encoder buffers its output; call json_encoder_flush once the
// root value is complete.
//
// All fields are private.
typedef struct json_encoder {
    io_writer w;
    so_string indent;
    uint8_t stack[json_max_depth];
    so_int depth;
    bool has_root;
    so_error* err;
    so_byte out_buf[512];
    so_int out_n;
} json_encoder;

// json_new_encoder returns an encoder that writes compact JSON to w. It does
// not allocate heap memory. Call json_encoder_flush when the document is complete.
json_encoder json_new_encoder(io_writer w);

// json_new_encoder_indent returns an encoder that formats output with the given
// indentation string (which must consist only of spaces or tabs). An empty
// indent produces compact output, identical to json_new_encoder.
json_encoder json_new_encoder_indent(io_writer w, so_string indent);

// json_encoder_begin_object writes '{'.
void json_encoder_begin_object(json_encoder* e);

// json_encoder_end_object writes '}'.
void json_encoder_end_object(json_encoder* e);

// json_encoder_begin_array writes '['.
void json_encoder_begin_array(json_encoder* e);

// json_encoder_end_array writes ']'.
void json_encoder_end_array(json_encoder* e);

// json_encoder_str writes a quoted, escaped string (also used for object keys).
// Sets json_err_value if s is not valid UTF-8.
void json_encoder_str(json_encoder* e, so_string s);

// json_encoder_cstr writes a NUL-terminated C string. s must not be NULL.
void json_encoder_cstr(json_encoder* e, const char* s);

// json_encoder_int writes a signed 64-bit integer.
void json_encoder_int(json_encoder* e, int64_t n);

// json_encoder_uint writes an unsigned 64-bit integer.
void json_encoder_uint(json_encoder* e, uint64_t n);

// json_encoder_float writes a floating-point number using the shortest
// round-trip form. Sets json_err_non_finite if f is NaN or infinite.
void json_encoder_float(json_encoder* e, double f);

// json_encoder_bool writes true or false.
void json_encoder_bool(json_encoder* e, bool b);

// json_encoder_null writes null.
void json_encoder_null(json_encoder* e);

// json_encoder_flush writes any buffered bytes to the underlying writer.
// Sets json_err_syntax if the document is incomplete (no root value or an
// unclosed container).
void json_encoder_flush(json_encoder* e);

// json_encoder_err returns the first error encountered, or NULL.
so_error* json_encoder_err(const json_encoder* e);
