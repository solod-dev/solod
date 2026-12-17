#include "so/bytes/bytes.h"
#include "so/testing/testing.h"
#include "so/utf8/utf8.h"

// The tests follow Go's buffer_test.go, plus fixed buffers and adapters.

// test_data is 'a'..'z' repeated, like Go's testString.
enum { n_data = 10000 };
static so_byte test_data[n_data];

// data returns test_data[lo:hi] as bytes.
static so_bytes data(so_int lo, so_int hi) {
    if (test_data[0] == 0) {
        for (so_int i = 0; i < n_data; i++) test_data[i] = (so_byte)('a' + i % 26);
    }
    return so_slice(so_make_slice(so_bytes, test_data), lo, hi);
}

// check checks that the buffer holds exactly s.
static void check(testing_t* t, const bytes_buffer* b, so_bytes s) {
    so_bytes got = bytes_buffer_bytes(b);
    testing_want_equal(t, bytes_buffer_len(b), s.len);
    testing_want_equal(t, got.len, s.len);
    testing_want_equal(t, bytes_buffer_string(b).len, s.len);
    testing_want_true(t, bytes_equal(got, s));
}

// fill writes fus to the buffer n times, alternating string and bytes
// writes, and checks that the contents follow. The buffer starts holding
// want[lo:hi], and want[lo:] must have room for the written data.
// It returns the new hi.
static so_int fill(testing_t* t, bytes_buffer* b, so_bytes want, so_int lo, so_int hi, so_int n, so_bytes fus) {
    check(t, b, so_slice(want, lo, hi));
    for (; n > 0; n--) {
        if (n % 2 == 0) {
            bytes_buffer_write(b, fus);
        } else {
            bytes_buffer_write_string(b, so_bytes_string(fus));
        }
        memcpy(want.data + hi, fus.data, (size_t)fus.len);
        hi += fus.len;
        check(t, b, so_slice(want, lo, hi));
    }
    return hi;
}

// empty reads the buffer in chunks of fub.len and checks that it yields s
// and then drains.
static void empty(testing_t* t, bytes_buffer* b, so_bytes s, so_bytes fub) {
    check(t, b, s);
    for (;;) {
        so_int n = 0;
        so_error* err = bytes_buffer_read(b, fub, &n);
        if (n == 0) {
            testing_want_true(t, err == &io_eof || fub.len == 0);
            break;
        }
        testing_want_equal(t, err, (so_error*)NULL);
        testing_want_true(t, bytes_equal(so_slice(fub, 0, n), so_slice(s, 0, n)));
        s = so_slice(s, n, s.len);
        check(t, b, s);
    }
    check(t, b, (so_bytes){0});
}

static void test_basic(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    bytes_buffer b = bytes_new_buffer(a);
    so_byte tmp[100];
    for (so_int i = 0; i < 5; i++) {
        testing_row(t, i);
        check(t, &b, (so_bytes){0});
        bytes_buffer_reset(&b);
        check(t, &b, (so_bytes){0});
        bytes_buffer_truncate(&b, 0);
        check(t, &b, (so_bytes){0});

        bytes_buffer_write(&b, data(0, 1));
        check(t, &b, data(0, 1));
        bytes_buffer_write_byte(&b, test_data[1]);
        check(t, &b, data(0, 2));
        bytes_buffer_write(&b, data(2, 26));
        check(t, &b, data(0, 26));
        bytes_buffer_truncate(&b, 26);
        check(t, &b, data(0, 26));
        bytes_buffer_truncate(&b, 20);
        check(t, &b, data(0, 20));

        empty(t, &b, data(0, 20), (so_bytes){tmp, 5, 5});
        empty(t, &b, (so_bytes){0}, so_make_slice(so_bytes, tmp));

        bytes_buffer_write_byte(&b, test_data[1]);
        so_byte c = 0;
        testing_want_equal(t, bytes_buffer_read_byte(&b, &c), (so_error*)NULL);
        testing_want_equal(t, c, test_data[1]);
        testing_want_equal(t, bytes_buffer_read_byte(&b, &c), &io_eof);
        testing_want_equal(t, bytes_buffer_read_byte(&b, NULL), &io_eof);
    }
    bytes_buffer_free(&b);
    check(t, &b, (so_bytes){0});
    testing_want_equal(t, bytes_buffer_cap(&b), 0);
    // A freed buffer can be reused.
    bytes_buffer_write_string(&b, so_str("again"));
    testing_want_equal(t, bytes_buffer_string(&b), so_str("again"));
    bytes_buffer_free(&b);
}

static void test_large_writes(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_bytes want = mem_make_slice(a, so_bytes, 5 * n_data, 5 * n_data);
    so_bytes tmp = mem_make_slice(a, so_bytes, n_data, n_data);
    bytes_buffer b = bytes_new_buffer(a);
    for (so_int i = 3; i < 30; i += 3) {
        testing_row(t, i);
        so_int hi = fill(t, &b, want, 0, 0, 5, data(0, n_data));
        empty(t, &b, so_slice(want, 0, hi), so_slice(tmp, 0, n_data / i));
    }
    check(t, &b, (so_bytes){0});
    bytes_buffer_free(&b);
    mem_delete_slice(a, tmp);
    mem_delete_slice(a, want);
}

static void test_large_reads(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_bytes want = mem_make_slice(a, so_bytes, 5 * n_data, 5 * n_data);
    so_bytes tmp = mem_make_slice(a, so_bytes, n_data, n_data);
    bytes_buffer b = bytes_new_buffer(a);
    for (so_int i = 3; i < 30; i += 3) {
        testing_row(t, i);
        so_int hi = fill(t, &b, want, 0, 0, 5, data(0, n_data / i));
        empty(t, &b, so_slice(want, 0, hi), tmp);
    }
    check(t, &b, (so_bytes){0});
    bytes_buffer_free(&b);
    mem_delete_slice(a, tmp);
    mem_delete_slice(a, want);
}

static void test_mixed(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    // Deterministic lengths instead of Go's random ones.
    so_int lens[] = {0, 1, 63, 64, 65, 9999, 100, 5000, 2, 4097, 777, 0, 3000, 10000, 1};
    enum { n = so_countof(lens) };
    so_bytes want = mem_make_slice(a, so_bytes, n * n_data, n * n_data);
    so_bytes tmp = mem_make_slice(a, so_bytes, n_data, n_data);
    bytes_buffer b = bytes_new_buffer(a);
    so_int lo = 0, hi = 0;
    for (so_int i = 0; i < n; i++) {
        testing_row(t, i);
        hi = fill(t, &b, want, lo, hi, 1, data(0, lens[i]));
        so_int rlen = lens[(i + 3) % n], got = 0;
        bytes_buffer_read(&b, so_slice(tmp, 0, rlen), &got);
        lo += got;
    }
    empty(t, &b, so_slice(want, lo, hi), tmp);
    bytes_buffer_free(&b);
    mem_delete_slice(a, tmp);
    mem_delete_slice(a, want);
}

static void test_fixed(testing_t* t) {
    // Initial contents come from buf[:len].
    so_byte mem[10] = {'0', '1', '2', '3'};
    bytes_buffer b = bytes_fixed_buffer((so_bytes){mem, 4, so_countof(mem)});
    testing_want_equal(t, bytes_buffer_cap(&b), 10);
    testing_want_equal(t, bytes_buffer_string(&b), so_str("0123"));
    testing_want_equal(t, bytes_buffer_available(&b), 6);
    bytes_buffer_write_string(&b, so_str("abcdef"));
    testing_want_equal(t, bytes_buffer_string(&b), so_str("0123abcdef"));
    testing_want_equal(t, bytes_buffer_available(&b), 0);
    testing_want_panic(t, bytes_buffer_write_byte(&b, 'x'));

    // Reading frees space at the front, which the next write reclaims.
    so_bytes next = bytes_buffer_next(&b, 3);
    testing_want_true(t, next.data == mem && next.len == 3 && next.cap == 10);
    bytes_buffer_write_string(&b, so_str("xyz"));
    testing_want_equal(t, bytes_buffer_string(&b), so_str("3abcdefxyz"));
    testing_want_true(t, bytes_buffer_bytes(&b).data == mem);
    testing_want_panic(t, bytes_buffer_grow(&b, 1));
    testing_want_panic(t, bytes_buffer_grow(&b, PTRDIFF_MAX));

    // Free only resets.
    bytes_buffer_free(&b);
    testing_want_equal(t, bytes_buffer_len(&b), 0);
    testing_want_equal(t, bytes_buffer_cap(&b), 10);

    // The zero value has no space.
    bytes_buffer z = {0};
    testing_want_equal(t, bytes_buffer_read_byte(&z, NULL), &io_eof);
    bytes_buffer_write_string(&z, so_str(""));
    testing_want_panic(t, bytes_buffer_write_byte(&z, 'x'));
    bytes_buffer_free(&z);
}

static void test_cap(testing_t* t) {
    so_byte mem[10];
    bytes_buffer b = bytes_fixed_buffer(so_make_slice(so_bytes, mem));
    testing_want_equal(t, bytes_buffer_cap(&b), 10);
    b = bytes_fixed_buffer((so_bytes){mem, 0, so_countof(mem)});
    bytes_buffer_write_string(&b, so_str("test"));
    testing_want_equal(t, bytes_buffer_cap(&b), 10);

    // An allocating buffer starts small but not tiny.
    mem_allocator* a = testing_allocator(t);
    b = bytes_new_buffer(a);
    testing_want_equal(t, bytes_buffer_cap(&b), 0);
    bytes_buffer_write_byte(&b, 'x');
    testing_want_equal(t, bytes_buffer_cap(&b), 64);
    bytes_buffer_free(&b);
}

// step_reader reads its string at most step bytes at a time, returning
// io_eof with the last chunk. A negative count is returned as is.
typedef struct {
    so_string s;
    so_int step;
    so_int count;   // if nonzero, the count to report
    so_error* err;  // error to return at the end instead of io_eof
} step_reader;

static so_error* step_read(void* self, so_bytes p, so_int* n) {
    step_reader* r = self;
    if (r->count != 0) {
        *n = r->count;
        return NULL;
    }
    so_int m = r->s.len < r->step ? r->s.len : r->step;
    if (m > p.len) m = p.len;
    if (m > 0) memcpy(p.data, r->s.data, (size_t)m);
    r->s = so_string_slice(r->s, m, r->s.len);
    *n = m;
    if (r->s.len == 0) return r->err != NULL ? r->err : &io_eof;
    return NULL;
}

static io_reader as_reader(step_reader* r) {
    return (io_reader){.self = r, .read = step_read};
}

static so_error err_test = errors_new("test error");

static void test_read_from(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_string src = so_bytes_string(data(0, n_data));
    so_int steps[] = {1, 7, 512, 513, 4096, n_data};
    for (so_int i = 0; i < so_countof(steps); i++) {
        testing_row(t, i);
        bytes_buffer b = bytes_new_buffer(a);
        bytes_buffer_write_string(&b, so_str("xy"));
        bytes_buffer_read_byte(&b, NULL);
        step_reader r = {.s = src, .step = steps[i]};
        int64_t n = 0;
        testing_want_equal(t, bytes_buffer_read_from(&b, as_reader(&r), &n), (so_error*)NULL);
        testing_want_equal(t, n, n_data);
        so_bytes got = bytes_buffer_bytes(&b);
        testing_want_equal(t, got.len, 1 + n_data);
        testing_want_equal(t, got.data[0], 'y');
        testing_want_true(t, bytes_equal(so_slice(got, 1, got.len), data(0, n_data)));
        bytes_buffer_free(&b);
    }

    // Errors other than io_eof are returned, and the data is kept.
    bytes_buffer b = bytes_new_buffer(a);
    step_reader r = {.s = so_str("hello"), .step = 2, .err = &err_test};
    int64_t n = 0;
    testing_want_equal(t, bytes_buffer_read_from(&b, as_reader(&r), &n), &err_test);
    testing_want_equal(t, n, 5);
    testing_want_equal(t, bytes_buffer_string(&b), so_str("hello"));
    // Each read gets at least bytes_min_read bytes of space.
    testing_want_true(t, bytes_buffer_available(&b) >= bytes_min_read - 5);
    // An empty reader adds nothing; n may be NULL.
    r = (step_reader){.step = 1};
    testing_want_equal(t, bytes_buffer_read_from(&b, as_reader(&r), NULL), (so_error*)NULL);
    testing_want_equal(t, bytes_buffer_string(&b), so_str("hello"));
    bytes_buffer_free(&b);

    // A fixed buffer reads into its remaining space.
    so_byte mem[8];
    b = bytes_fixed_buffer((so_bytes){mem, 0, so_countof(mem)});
    r = (step_reader){.s = so_str("abcdefgh"), .step = 3};
    testing_want_equal(t, bytes_buffer_read_from(&b, as_reader(&r), &n), (so_error*)NULL);
    testing_want_equal(t, n, 8);
    testing_want_equal(t, bytes_buffer_string(&b), so_str("abcdefgh"));
    // A full fixed buffer can't read more, even if the reader is done.
    r = (step_reader){.step = 1};
    testing_want_panic(t, bytes_buffer_read_from(&b, as_reader(&r), NULL));
    // But it can slide the data to make room.
    bytes_buffer_next(&b, 2);
    r = (step_reader){.s = so_str("ij"), .step = 1};
    testing_want_equal(t, bytes_buffer_read_from(&b, as_reader(&r), NULL), (so_error*)NULL);
    testing_want_equal(t, bytes_buffer_string(&b), so_str("cdefghij"));
}

static void test_read_from_invalid(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    bytes_buffer b = bytes_new_buffer(a);
    step_reader r = {.count = -1};
    testing_want_panic(t, bytes_buffer_read_from(&b, as_reader(&r), NULL));
    r = (step_reader){.count = bytes_min_read * 4};
    testing_want_panic(t, bytes_buffer_read_from(&b, as_reader(&r), NULL));
    // The buffer stays empty.
    testing_want_equal(t, bytes_buffer_len(&b), 0);
    bytes_buffer_free(&b);
}

// limit_writer accepts at most limit bytes per write, and returns err (if
// set) or no error when it accepts less. A nonzero count is reported as is.
typedef struct {
    bytes_buffer* dst;
    so_int limit;
    so_int count;
    so_error* err;
} limit_writer;

static so_error* limit_write(void* self, so_bytes p, so_int* n) {
    limit_writer* w = self;
    if (w->count != 0) {
        *n = w->count;
        return NULL;
    }
    so_int m = p.len < w->limit ? p.len : w->limit;
    bytes_buffer_write(w->dst, so_slice(p, 0, m));
    *n = m;
    return m < p.len ? w->err : NULL;
}

static io_writer as_writer(limit_writer* w) {
    return (io_writer){.self = w, .write = limit_write};
}

static void test_write_to(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    bytes_buffer src = bytes_new_buffer(a);
    for (so_int i = 3; i < 30; i += 3) {
        testing_row(t, i);
        so_bytes s = data(0, n_data / i);
        bytes_buffer_write(&src, s);
        bytes_buffer dst = bytes_new_buffer(a);
        int64_t n = 0;
        testing_want_equal(t, bytes_buffer_write_to(&src, bytes_buffer_as_writer(&dst), &n), (so_error*)NULL);
        testing_want_equal(t, n, s.len);
        check(t, &dst, s);
        check(t, &src, (so_bytes){0});
        // A drained buffer reuses its whole storage.
        testing_want_equal(t, bytes_buffer_available(&src), bytes_buffer_cap(&src));
        bytes_buffer_free(&dst);
    }
    // An empty buffer writes nothing.
    limit_writer lw = {.count = 99};
    int64_t n = -1;
    testing_want_equal(t, bytes_buffer_write_to(&src, as_writer(&lw), &n), (so_error*)NULL);
    testing_want_equal(t, n, 0);

    // A short write without an error.
    bytes_buffer dst = bytes_new_buffer(a);
    bytes_buffer_write_string(&src, so_str("hello"));
    lw = (limit_writer){.dst = &dst, .limit = 2};
    testing_want_equal(t, bytes_buffer_write_to(&src, as_writer(&lw), &n), &io_err_short_write);
    testing_want_equal(t, n, 2);
    testing_want_equal(t, bytes_buffer_string(&src), so_str("llo"));
    // A short write with an error.
    lw.err = &err_test;
    testing_want_equal(t, bytes_buffer_write_to(&src, as_writer(&lw), NULL), &err_test);
    testing_want_equal(t, bytes_buffer_string(&src), so_str("o"));
    testing_want_equal(t, bytes_buffer_string(&dst), so_str("hell"));
    // Invalid counts panic.
    lw = (limit_writer){.count = -1};
    testing_want_panic(t, bytes_buffer_write_to(&src, as_writer(&lw), NULL));
    lw = (limit_writer){.count = 2};
    testing_want_panic(t, bytes_buffer_write_to(&src, as_writer(&lw), NULL));
    bytes_buffer_free(&dst);
    bytes_buffer_free(&src);
}

static void test_rune_io(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    enum { n_rune = 1000 };
    so_byte want[utf8_utf_max * n_rune];
    bytes_buffer b = bytes_new_buffer(a);
    so_int n = 0;
    for (so_rune r = 0; r < n_rune; r++) {
        n += utf8_encode_rune(so_slice(so_make_slice(so_bytes, want), n, utf8_utf_max * n_rune), r);
        bytes_buffer_write_rune(&b, r);
        testing_want_equal(t, bytes_buffer_len(&b), n);
    }
    testing_want_true(t, bytes_equal(bytes_buffer_bytes(&b), (so_bytes){want, n, n}));
    for (so_rune r = 0; r < n_rune; r++) {
        so_rune got = -1;
        so_int size = -1;
        testing_want_equal(t, bytes_buffer_read_rune(&b, &got, &size), (so_error*)NULL);
        testing_want_equal(t, got, r);
        testing_want_equal(t, size, utf8_rune_len(r));
    }
    so_rune got = -1;
    so_int size = -1;
    testing_want_equal(t, bytes_buffer_read_rune(&b, &got, &size), &io_eof);
    testing_want_equal(t, got, 0);
    testing_want_equal(t, size, 0);
    testing_want_equal(t, bytes_buffer_read_rune(&b, NULL, NULL), &io_eof);

    // Invalid UTF-8 is read one byte at a time as utf8_rune_error.
    bytes_buffer_write_string(&b, so_str("\xff\xe4\xb8z"));
    so_rune wants[] = {utf8_rune_error, utf8_rune_error, utf8_rune_error, 'z'};
    for (so_int i = 0; i < so_countof(wants); i++) {
        testing_row(t, i);
        testing_want_equal(t, bytes_buffer_read_rune(&b, &got, &size), (so_error*)NULL);
        testing_want_equal(t, got, wants[i]);
        testing_want_equal(t, size, 1);
    }
    bytes_buffer_free(&b);
}

static void test_write_invalid_rune(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_rune runes[] = {-1, 0x10FFFF + 1, 0xD800};
    for (so_int i = 0; i < so_countof(runes); i++) {
        testing_row(t, i);
        bytes_buffer b = bytes_new_buffer(a);
        bytes_buffer_write_rune(&b, runes[i]);
        testing_want_equal(t, bytes_buffer_string(&b), so_str("�"));
        bytes_buffer_free(&b);
    }
}

static void test_next(testing_t* t) {
    so_byte mem[] = {0, 1, 2, 3, 4};
    so_byte tmp[5];
    for (so_int i = 0; i <= 5; i++) {
        for (so_int j = i; j <= 5; j++) {
            for (so_int k = 0; k <= 6; k++) {
                testing_row(t, i * 100 + j * 10 + k);
                // A buffer of length j at offset i, asked for next(k).
                bytes_buffer b = bytes_fixed_buffer((so_bytes){mem, j, so_countof(mem)});
                so_int n = -1;
                bytes_buffer_read(&b, (so_bytes){tmp, i, so_countof(tmp)}, &n);
                testing_want_equal(t, n, i);
                so_bytes bb = bytes_buffer_next(&b, k);
                so_int want = k < j - i ? k : j - i;
                testing_want_equal(t, bb.len, want);
                for (so_int l = 0; l < bb.len; l++) testing_want_equal(t, bb.data[l], (so_byte)(l + i));
                testing_want_equal(t, bytes_buffer_len(&b), j - i - want);
            }
        }
    }
    bytes_buffer b = bytes_fixed_buffer(so_make_slice(so_bytes, mem));
    testing_want_panic(t, bytes_buffer_next(&b, -1));
}

static void test_grow(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_int lens[] = {0, 100, 1000, 10000, 100000};
    so_byte tmp[72];
    for (so_int gi = 0; gi < so_countof(lens); gi++) {
        for (so_int si = 0; si < so_countof(lens); si++) {
            testing_row(t, gi * 10 + si);
            so_int grow_len = lens[gi], start_len = lens[si];
            bytes_buffer b = bytes_new_buffer(a);
            for (so_int i = 0; i < start_len; i++) bytes_buffer_write_byte(&b, 'x');
            // Reading moves the offset, which is good to test.
            so_int read = 0;
            bytes_buffer_read(&b, so_make_slice(so_bytes, tmp), &read);
            bytes_buffer_grow(&b, grow_len);
            testing_want_true(t, bytes_buffer_available(&b) >= grow_len);
            // Writing after grow doesn't reallocate.
            so_byte* ptr = b.buf.data;
            for (so_int i = 0; i < grow_len; i++) bytes_buffer_write_byte(&b, 'y');
            testing_want_true(t, b.buf.data == ptr);
            so_bytes got = bytes_buffer_bytes(&b);
            testing_want_equal(t, got.len, start_len - read + grow_len);
            so_int bad = 0;
            for (so_int i = 0; i < got.len; i++) {
                bad += got.data[i] != (i < start_len - read ? 'x' : 'y');
            }
            testing_want_equal(t, bad, 0);
            bytes_buffer_free(&b);
        }
    }
    bytes_buffer b = bytes_new_buffer(a);
    testing_want_panic(t, bytes_buffer_grow(&b, -1));
    bytes_buffer_write_byte(&b, 'x');
    testing_want_panic(t, bytes_buffer_grow(&b, PTRDIFF_MAX));
    testing_want_equal(t, bytes_buffer_string(&b), so_str("x"));
    bytes_buffer_free(&b);
}

static void test_truncate(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    bytes_buffer b = bytes_new_buffer(a);
    bytes_buffer_write_string(&b, so_str("hello, world"));
    bytes_buffer_next(&b, 7);
    bytes_buffer_truncate(&b, 3);
    testing_want_equal(t, bytes_buffer_string(&b), so_str("wor"));
    // Read bytes still take up space until the buffer is reset.
    testing_want_equal(t, bytes_buffer_available(&b), bytes_buffer_cap(&b) - 10);
    testing_want_panic(t, bytes_buffer_truncate(&b, 4));
    testing_want_panic(t, bytes_buffer_truncate(&b, -1));
    bytes_buffer_truncate(&b, 0);
    testing_want_equal(t, bytes_buffer_len(&b), 0);
    testing_want_equal(t, bytes_buffer_available(&b), bytes_buffer_cap(&b));
    bytes_buffer_free(&b);
}

static void test_read_empty(testing_t* t) {
    // Reading into an empty slice at EOF is not an error.
    bytes_buffer b = {0};
    so_int n = -1;
    testing_want_equal(t, bytes_buffer_read(&b, (so_bytes){0}, &n), (so_error*)NULL);
    testing_want_equal(t, n, 0);
    so_byte tmp[1];
    testing_want_equal(t, bytes_buffer_read(&b, so_make_slice(so_bytes, tmp), &n), &io_eof);
    testing_want_equal(t, n, 0);
    testing_want_equal(t, bytes_buffer_read(&b, so_make_slice(so_bytes, tmp), NULL), &io_eof);
}

static void test_growth(testing_t* t) {
    // The buffer slides its data down instead of growing forever.
    mem_allocator* a = testing_allocator(t);
    bytes_buffer b = bytes_new_buffer(a);
    so_byte buf[1024] = {0};
    so_bytes p = so_make_slice(so_bytes, buf);
    bytes_buffer_write(&b, so_slice(p, 0, 1));
    so_int cap0 = 0;
    for (so_int i = 0; i < 5 << 10; i++) {
        bytes_buffer_write(&b, p);
        bytes_buffer_read(&b, p, NULL);
        if (i == 0) cap0 = bytes_buffer_cap(&b);
    }
    // grow allows for 2x capacity slop before sliding, so allow 3x.
    testing_want_true(t, bytes_buffer_cap(&b) <= cap0 * 3);
    bytes_buffer_free(&b);
}

static void test_adapters(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    bytes_buffer b = bytes_new_buffer(a);
    io_writer w = bytes_buffer_as_writer(&b);
    so_int n = 0;
    testing_want_equal(t, io_write_string(w, so_str("hello"), &n), (so_error*)NULL);
    testing_want_equal(t, n, 5);
    io_reader r = bytes_buffer_as_reader(&b);
    so_byte tmp[3];
    so_bytes p = so_make_slice(so_bytes, tmp);
    testing_want_equal(t, io_reader_read(r, p, &n), (so_error*)NULL);
    testing_want_equal(t, so_bytes_string(so_slice(p, 0, n)), so_str("hel"));
    testing_want_equal(t, io_reader_read(r, p, &n), (so_error*)NULL);
    testing_want_equal(t, so_bytes_string(so_slice(p, 0, n)), so_str("lo"));
    testing_want_equal(t, io_reader_read(r, p, &n), &io_eof);
    testing_want_equal(t, n, 0);
    bytes_buffer_free(&b);
}

static const testing_test tests[] = {
    {"basic", test_basic},
    {"large_writes", test_large_writes},
    {"large_reads", test_large_reads},
    {"mixed", test_mixed},
    {"fixed", test_fixed},
    {"cap", test_cap},
    {"read_from", test_read_from},
    {"read_from_invalid", test_read_from_invalid},
    {"write_to", test_write_to},
    {"rune_io", test_rune_io},
    {"write_invalid_rune", test_write_invalid_rune},
    {"next", test_next},
    {"grow", test_grow},
    {"truncate", test_truncate},
    {"read_empty", test_read_empty},
    {"growth", test_growth},
    {"adapters", test_adapters},
};

const testing_suite bytes_buffer_tests = {"bytes_buffer", tests, so_countof(tests)};
