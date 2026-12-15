#include "so/binary/binary.h"
#include "so/testing/testing.h"

static void example_big_endian(testing_t* t) {
    // Read the width and height from a PNG IHDR chunk. PNG stores
    // integers in big-endian (network) order.
    so_byte ihdr[] = {0x00, 0x00, 0x02, 0x80, 0x00, 0x00, 0x01, 0xe0};
    so_bytes b = so_make_slice(so_bytes, ihdr);
    testing_want_equal(t, binary_be_uint32(b), 640);
    testing_want_equal(t, binary_be_uint32(so_slice(b, 4, 8)), 480);

    // Write a value in place.
    binary_be_put_uint16(b, 0xcafe);
    testing_want_equal(t, b.data[0], 0xca);
    testing_want_equal(t, b.data[1], 0xfe);
}

static void example_little_endian(testing_t* t) {
    // Read the sample rate from a WAV header. WAV stores integers in
    // little-endian order.
    so_byte rate[] = {0x44, 0xac, 0x00, 0x00};
    testing_want_equal(t, binary_le_uint32(so_make_slice(so_bytes, rate)), 44100);
}

static void example_append(testing_t* t) {
    // Build a message: a 2-byte type and a 4-byte length, both big-endian.
    // Append does not allocate, so the buffer needs enough capacity.
    so_byte buf[16];
    so_bytes msg = {buf, 0, so_countof(buf)};
    msg = binary_be_append_uint16(msg, 7);
    msg = binary_be_append_uint32(msg, 1024);
    testing_want_equal(t, so_bytes_string(msg), so_str("\x00\x07\x00\x00\x04\x00"));
}

static const testing_test tests[] = {
    {"big_endian", example_big_endian},
    {"little_endian", example_little_endian},
    {"append", example_append},
};

const testing_suite binary_examples = {"binary_examples", tests, so_countof(tests)};
