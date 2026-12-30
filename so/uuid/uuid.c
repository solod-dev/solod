// Copyright 2026 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/binary/binary.h"
#include "so/crand/crand.h"
#include "so/hex/hex.h"
#include "so/uuid/uuid.h"

so_error uuid_err_invalid = errors_new("uuid: invalid uuid");

static inline void set_version(uuid_uuid* u, so_byte ver) {
    u->bytes[6] = (so_byte)((u->bytes[6] & 0x0f) | (ver << 4));
}

static inline void set_variant(uuid_uuid* u) {
    u->bytes[8] = (so_byte)((u->bytes[8] & 0x3f) | 0x80);
}

uuid_uuid uuid_new_v4(void) {
    uuid_uuid u;
    crand_read(so_make_slice(so_bytes, u.bytes));
    set_version(&u, 4);
    set_variant(&u);
    return u;
}

uuid_uuid uuid_new_v7(void) {
    return uuid_new_v7_at(time_now());
}

uuid_uuid uuid_new_v7_at(time_time t) {
    // UUIDv7 is defined in RFC 9562 section 5.7 as:
    //  0                   1                   2                   3
    //  0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
    // +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
    // |                           unix_ts_ms                          |
    // +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
    // |          unix_ts_ms           |  ver  |       rand_a          |
    // +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
    // |var|                        rand_b                             |
    // +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
    // |                            rand_b                             |
    // +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
    //
    // We store a 12 bit sub-millisecond timestamp fraction in the rand_a section,
    // as optionally permitted by the RFC.
    int64_t secs = time_time_unix(t);
    uint64_t ms = 0;
    uint64_t sub = 0;
    if (secs >= 0) {
        uint64_t nanos = (uint64_t)time_time_nanosecond(t);
        uint64_t msecs = nanos / 1000000ULL;
        uint64_t frac = nanos - msecs * 1000000ULL;
        if ((uint64_t)secs > (0xffffffffffffULL - msecs) / 1000ULL) {
            ms = 0xffffffffffffULL;
            sub = 0xfffULL;
        } else {
            ms = (uint64_t)secs * 1000ULL + msecs;
            sub = (frac * 4096ULL) / 1000000ULL;
        }
    }

    // 48-bit Unix timestamp in ms + 4-bit version (7) + 12-bit sub-ms fraction.
    uint64_t hibits = (ms << 16) | ((uint64_t)7 << 12) | (sub & 0xfffULL);

    uuid_uuid u;
    so_bytes b = so_make_slice(so_bytes, u.bytes);
    binary_be_put_uint64(so_slice(b, 0, 8), hibits);
    crand_read(so_slice(b, 8, 16));
    set_variant(&u);
    return u;
}

static bool decode_part(so_byte* dst, so_int dst_len, const so_byte* src, so_int src_len) {
    so_bytes d = {dst, dst_len, dst_len};
    so_bytes s = {(so_byte*)src, src_len, src_len};
    return hex_decode(d, s, NULL) == NULL;
}

so_error* uuid_parse(so_string s, uuid_uuid* out) {
    so_assert(out != NULL, "uuid: nil out");
    *out = uuid_nil();

    if (s.len == 9 + uuid_len) {
        // urn:uuid:00000000-0000-0000-0000-000000000000
        if (memcmp(s.data, "urn:uuid:", 9) != 0) {
            return &uuid_err_invalid;
        }
        s = so_string_slice(s, 9, s.len);
    } else if (s.len == 2 + uuid_len) {
        // {00000000-0000-0000-0000-000000000000}
        if (s.data[0] != '{' || s.data[s.len - 1] != '}') {
            return &uuid_err_invalid;
        }
        s = so_string_slice(s, 1, s.len - 1);
    } else if (s.len == 32) {
        // 00000000000000000000000000000000
        uuid_uuid dst;
        if (!decode_part(dst.bytes, 16, s.data, 32)) {
            return &uuid_err_invalid;
        }
        *out = dst;
        return NULL;
    }

    // 00000000-0000-0000-0000-000000000000
    if (s.len != uuid_len) {
        return &uuid_err_invalid;
    }
    if (s.data[8] != '-' || s.data[13] != '-' || s.data[18] != '-' || s.data[23] != '-') {
        return &uuid_err_invalid;
    }

    uuid_uuid dst;
    if (!decode_part(dst.bytes + 0, 4, s.data + 0, 8) ||
        !decode_part(dst.bytes + 4, 2, s.data + 9, 4) ||
        !decode_part(dst.bytes + 6, 2, s.data + 14, 4) ||
        !decode_part(dst.bytes + 8, 2, s.data + 19, 4) ||
        !decode_part(dst.bytes + 10, 6, s.data + 24, 12)) {
        return &uuid_err_invalid;
    }

    *out = dst;
    return NULL;
}

uuid_uuid uuid_must_parse(so_string s) {
    uuid_uuid u;
    if (uuid_parse(s, &u) != NULL) {
        so_panic("uuid: invalid uuid");
    }
    return u;
}

so_string uuid_string(uuid_uuid u, so_bytes dst) {
    so_assert(dst.len >= uuid_len, "uuid: buffer too short");
    so_bytes src = so_make_slice(so_bytes, u.bytes);
    hex_encode(so_slice(dst, 0, 8), so_slice(src, 0, 4));
    dst.data[8] = '-';
    hex_encode(so_slice(dst, 9, 13), so_slice(src, 4, 6));
    dst.data[13] = '-';
    hex_encode(so_slice(dst, 14, 18), so_slice(src, 6, 8));
    dst.data[18] = '-';
    hex_encode(so_slice(dst, 19, 23), so_slice(src, 8, 10));
    dst.data[23] = '-';
    hex_encode(so_slice(dst, 24, 36), so_slice(src, 10, 16));
    return (so_string){dst.data, uuid_len};
}

time_time uuid_time(uuid_uuid u) {
    if (uuid_version(u) != 7) {
        return (time_time){0};
    }
    uint64_t hi = binary_be_uint64(so_make_slice(so_bytes, u.bytes));
    int64_t ms = (int64_t)(hi >> 16);
    return time_unix_milli(ms);
}

bool uuid_equal(uuid_uuid a, uuid_uuid b) {
    return memcmp(a.bytes, b.bytes, sizeof(a.bytes)) == 0;
}

so_int uuid_compare(uuid_uuid a, uuid_uuid b) {
    int c = memcmp(a.bytes, b.bytes, sizeof(a.bytes));
    return c < 0 ? -1 : (c > 0 ? 1 : 0);
}
