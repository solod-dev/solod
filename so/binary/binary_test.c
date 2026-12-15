#include "so/binary/binary.h"
#include "so/testing/testing.h"

// Test vectors come from Go's encoding/binary (see gen/binary): the bytes
// of each value truncated to 16, 32, and 64 bits, in both byte orders.

typedef struct {
    uint64_t v;
    so_byte be16[2], le16[2];
    so_byte be32[4], le32[4];
    so_byte be64[8], le64[8];
} order_case;
static const order_case order_cases[] = {
#include "so/binary/testdata/order.inc"
};

// The functions of one byte order for one size.
typedef struct {
    uint16_t (*get)(so_bytes);
    void (*put)(so_bytes, uint16_t);
    so_bytes (*append)(so_bytes, uint16_t);
} order16;
typedef struct {
    uint32_t (*get)(so_bytes);
    void (*put)(so_bytes, uint32_t);
    so_bytes (*append)(so_bytes, uint32_t);
} order32;
typedef struct {
    uint64_t (*get)(so_bytes);
    void (*put)(so_bytes, uint64_t);
    so_bytes (*append)(so_bytes, uint64_t);
} order64;

static const order16 be16 = {binary_be_uint16, binary_be_put_uint16, binary_be_append_uint16};
static const order16 le16 = {binary_le_uint16, binary_le_put_uint16, binary_le_append_uint16};
static const order32 be32 = {binary_be_uint32, binary_be_put_uint32, binary_be_append_uint32};
static const order32 le32 = {binary_le_uint32, binary_le_put_uint32, binary_le_append_uint32};
static const order64 be64 = {binary_be_uint64, binary_be_put_uint64, binary_be_append_uint64};
static const order64 le64 = {binary_le_uint64, binary_le_put_uint64, binary_le_append_uint64};

// Like Go's TestByteOrder, append after a few bytes, so that the value lands
// at an unaligned address.
enum { offset = 3 };

static so_string want_string(const so_byte* want, so_int n) {
    return (so_string){want, n};
}

// buffer fills buf with a marker byte and returns it as a slice of length n.
static so_bytes buffer(so_byte* buf, so_int size, so_int n) {
    memset(buf, 0xee, (size_t)size);
    return (so_bytes){buf, n, size};
}

// untouched reports whether b holds only the marker byte.
static bool untouched(so_bytes b) {
    for (so_int i = 0; i < b.len; i++) {
        if (b.data[i] != 0xee) return false;
    }
    return true;
}

static void check16(testing_t* t, order16 o, uint16_t v, const so_byte* want) {
    so_byte buf[16];
    so_string w = want_string(want, 2);

    testing_want_equal(t, o.get(so_string_bytes(w)), v);

    so_bytes b = buffer(buf, 16, 16);
    o.put(b, v);
    testing_want_equal(t, so_bytes_string(so_slice(b, 0, 2)), w);
    testing_want_true(t, untouched(so_slice(b, 2, 16)));

    b = o.append(buffer(buf, 16, offset), v);
    testing_want_true(t, b.data == buf);
    testing_want_equal(t, b.len, offset + 2);
    testing_want_true(t, untouched(so_slice(b, 0, offset)));
    testing_want_equal(t, so_bytes_string(so_slice(b, offset, b.len)), w);
    testing_want_equal(t, o.get(so_slice(b, offset, b.len)), v);
    testing_want_true(t, untouched(so_slice(b, b.len, 16)));
}

static void check32(testing_t* t, order32 o, uint32_t v, const so_byte* want) {
    so_byte buf[16];
    so_string w = want_string(want, 4);

    testing_want_equal(t, o.get(so_string_bytes(w)), v);

    so_bytes b = buffer(buf, 16, 16);
    o.put(b, v);
    testing_want_equal(t, so_bytes_string(so_slice(b, 0, 4)), w);
    testing_want_true(t, untouched(so_slice(b, 4, 16)));

    b = o.append(buffer(buf, 16, offset), v);
    testing_want_true(t, b.data == buf);
    testing_want_equal(t, b.len, offset + 4);
    testing_want_true(t, untouched(so_slice(b, 0, offset)));
    testing_want_equal(t, so_bytes_string(so_slice(b, offset, b.len)), w);
    testing_want_equal(t, o.get(so_slice(b, offset, b.len)), v);
    testing_want_true(t, untouched(so_slice(b, b.len, 16)));
}

static void check64(testing_t* t, order64 o, uint64_t v, const so_byte* want) {
    so_byte buf[16];
    so_string w = want_string(want, 8);

    testing_want_equal(t, o.get(so_string_bytes(w)), v);

    so_bytes b = buffer(buf, 16, 16);
    o.put(b, v);
    testing_want_equal(t, so_bytes_string(so_slice(b, 0, 8)), w);
    testing_want_true(t, untouched(so_slice(b, 8, 16)));

    b = o.append(buffer(buf, 16, offset), v);
    testing_want_true(t, b.data == buf);
    testing_want_equal(t, b.len, offset + 8);
    testing_want_true(t, untouched(so_slice(b, 0, offset)));
    testing_want_equal(t, so_bytes_string(so_slice(b, offset, b.len)), w);
    testing_want_equal(t, o.get(so_slice(b, offset, b.len)), v);
    testing_want_true(t, untouched(so_slice(b, b.len, 16)));
}

static void test_big_endian(testing_t* t) {
    for (so_int i = 0; i < so_countof(order_cases); i++) {
        testing_row(t, i);
        const order_case* c = &order_cases[i];
        check16(t, be16, (uint16_t)c->v, c->be16);
        check32(t, be32, (uint32_t)c->v, c->be32);
        check64(t, be64, c->v, c->be64);
    }
}

static void test_little_endian(testing_t* t) {
    for (so_int i = 0; i < so_countof(order_cases); i++) {
        testing_row(t, i);
        const order_case* c = &order_cases[i];
        check16(t, le16, (uint16_t)c->v, c->le16);
        check32(t, le32, (uint32_t)c->v, c->le32);
        check64(t, le64, c->v, c->le64);
    }
}

// Like Go's TestEarlyBoundsChecks: a buffer one byte short panics before
// anything is read or written.
static void test_short_buffer(testing_t* t) {
    so_byte buf[16];
    so_bytes all = buffer(buf, 16, 16);

    testing_want_panic(t, binary_be_uint16(so_slice(all, 0, 1)));
    testing_want_panic(t, binary_be_uint32(so_slice(all, 0, 3)));
    testing_want_panic(t, binary_be_uint64(so_slice(all, 0, 7)));
    testing_want_panic(t, binary_le_uint16(so_slice(all, 0, 1)));
    testing_want_panic(t, binary_le_uint32(so_slice(all, 0, 3)));
    testing_want_panic(t, binary_le_uint64(so_slice(all, 0, 7)));

    testing_want_panic(t, binary_be_put_uint16(so_slice(all, 0, 1), 0));
    testing_want_panic(t, binary_be_put_uint32(so_slice(all, 0, 3), 0));
    testing_want_panic(t, binary_be_put_uint64(so_slice(all, 0, 7), 0));
    testing_want_panic(t, binary_le_put_uint16(so_slice(all, 0, 1), 0));
    testing_want_panic(t, binary_le_put_uint32(so_slice(all, 0, 3), 0));
    testing_want_panic(t, binary_le_put_uint64(so_slice(all, 0, 7), 0));
    testing_want_true(t, untouched(all));

    // The free capacity is one byte short of the value's size.
    testing_want_panic(t, binary_be_append_uint16(so_slice(all, 0, 15), 0));
    testing_want_panic(t, binary_be_append_uint32(so_slice(all, 0, 13), 0));
    testing_want_panic(t, binary_be_append_uint64(so_slice(all, 0, 9), 0));
    testing_want_panic(t, binary_le_append_uint16(so_slice(all, 0, 15), 0));
    testing_want_panic(t, binary_le_append_uint32(so_slice(all, 0, 13), 0));
    testing_want_panic(t, binary_le_append_uint64(so_slice(all, 0, 9), 0));
    testing_want_true(t, untouched(all));
}

static const testing_test tests[] = {
    {"big_endian", test_big_endian},
    {"little_endian", test_little_endian},
    {"short_buffer", test_short_buffer},
};

const testing_suite binary_tests = {"binary", tests, so_countof(tests)};
