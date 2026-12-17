#include "so/rand/rand.h"
#include "so/testing/testing.h"

// Test vectors come from Go's math/rand/v2 (see gen/rand). Every rand_rand
// in them is seeded with rand_new_pcg(1, 2).

typedef struct {
    uint64_t seed1, seed2;
    uint64_t want[16];
} pcg_case;
static const pcg_case pcg_cases[] = {
#include "so/rand/testdata/pcg.inc"
};

typedef struct {
    uint64_t seed1, seed2;
    so_int steps;
    so_string enc;
} marshal_case;
static const marshal_case marshal_cases[] = {
#include "so/rand/testdata/marshal.inc"
};

typedef struct {
    uint64_t u64;
    int64_t i64;
    uint32_t u32;
    int32_t i32;
    uint64_t f64;  // bits
    uint32_t f32;  // bits
} plain_case;
static const plain_case plain_cases[] = {
#include "so/rand/testdata/plain.inc"
};

typedef struct {
    uint64_t n, want;
} uint64n_case;
static const uint64n_case uint64n_cases[] = {
#include "so/rand/testdata/uint64n.inc"
};

typedef struct {
    int64_t n, want;
} int64n_case;
static const int64n_case int64n_cases[] = {
#include "so/rand/testdata/int64n.inc"
};

typedef struct {
    uint32_t n, want;
} uint32n_case;
static const uint32n_case uint32n_cases[] = {
#include "so/rand/testdata/uint32n.inc"
};
static const uint32n_case uintn_cases[] = {
#include "so/rand/testdata/uintn.inc"
};

typedef struct {
    int32_t n, want;
} int32n_case;
static const int32n_case int32n_cases[] = {
#include "so/rand/testdata/int32n.inc"
};
static const int32n_case intn_cases[] = {
#include "so/rand/testdata/intn.inc"
};

typedef struct {
    uint64_t n;
    uint64_t vals[8];
    uint64_t want;
    so_int used;
} seq_case;
static const seq_case seq_cases[] = {
#include "so/rand/testdata/seq.inc"
};

typedef struct {
    uint64_t norm, exp;  // bits
} dist_case;
static const dist_case dist_cases[] = {
#include "so/rand/testdata/dist.inc"
};

typedef struct {
    uint64_t vals[8];
    so_int used;
    uint64_t want;  // bits
} head_case;
static const head_case norm_cases[] = {
#include "so/rand/testdata/norm.inc"
};
static const head_case exp_cases[] = {
#include "so/rand/testdata/exp.inc"
};

static const dist_case tail_cases[] = {
#include "so/rand/testdata/tail.inc"
};

static rand_pcg new_pcg(void) {
    return rand_new_pcg(1, 2);
}

// seq is a source that returns fixed values and counts them.
typedef struct {
    const uint64_t* vals;
    so_int len, used;
} seq;

static uint64_t seq_uint64(void* self) {
    seq* s = self;
    so_assert(s->used < s->len, "seq: out of values");
    return s->vals[s->used++];
}

static uint64_t f64_bits(double f) {
    uint64_t b;
    memcpy(&b, &f, 8);
    return b;
}

static uint32_t f32_bits(float f) {
    uint32_t b;
    memcpy(&b, &f, 4);
    return b;
}

// --- PCG ---

static void test_pcg(testing_t* t) {
    for (so_int i = 0; i < so_countof(pcg_cases); i++) {
        testing_row(t, i);
        const pcg_case* c = &pcg_cases[i];
        rand_pcg p = rand_new_pcg(c->seed1, c->seed2);
        for (so_int j = 0; j < so_countof(c->want); j++) {
            testing_want_equal(t, rand_pcg_uint64(&p), c->want[j]);
        }
    }
}

static void test_pcg_zero(testing_t* t) {
    rand_pcg z = {0};
    rand_pcg p = rand_new_pcg(0, 0);
    for (so_int i = 0; i < 8; i++) {
        testing_want_equal(t, rand_pcg_uint64(&z), rand_pcg_uint64(&p));
    }
}

static void test_pcg_seed(testing_t* t) {
    rand_pcg p = rand_new_pcg(7, 8);
    rand_pcg_uint64(&p);
    rand_pcg_seed(&p, 1, 2);
    rand_pcg q = new_pcg();
    for (so_int i = 0; i < 8; i++) {
        testing_want_equal(t, rand_pcg_uint64(&p), rand_pcg_uint64(&q));
    }
}

static void test_pcg_marshal(testing_t* t) {
    so_byte buf[rand_pcg_binary_len];
    for (so_int i = 0; i < so_countof(marshal_cases); i++) {
        testing_row(t, i);
        const marshal_case* c = &marshal_cases[i];
        rand_pcg p = rand_new_pcg(c->seed1, c->seed2);
        for (so_int j = 0; j < c->steps; j++) rand_pcg_uint64(&p);
        so_bytes b = rand_pcg_append_binary(&p, (so_bytes){buf, 0, so_countof(buf)});
        testing_want_equal(t, so_bytes_string(b), c->enc);

        // Unmarshaling restores the state, so both generators continue alike.
        rand_pcg q = rand_new_pcg(5, 6);
        testing_want_equal(t, rand_pcg_unmarshal_binary(&q, b), NULL);
        testing_want_equal(t, rand_pcg_uint64(&q), rand_pcg_uint64(&p));
    }
}

static void test_pcg_append(testing_t* t) {
    // Appending keeps the existing bytes.
    so_byte buf[32];
    so_bytes b = {buf, 0, so_countof(buf)};
    b = so_append(b, 'x');
    rand_pcg p = new_pcg();
    b = rand_pcg_append_binary(&p, b);
    testing_want_equal(t, b.len, 1 + rand_pcg_binary_len);
    testing_want_equal(t, buf[0], 'x');
    testing_want_equal(t, rand_pcg_unmarshal_binary(&p, so_slice(b, 1, b.len)), NULL);

    // A buffer that is too small panics.
    so_byte small[rand_pcg_binary_len - 1];
    testing_want_panic(t, rand_pcg_append_binary(&p, (so_bytes){small, 0, so_countof(small)}));
}

static void test_pcg_unmarshal_invalid(testing_t* t) {
    so_string bad[] = {
        so_str(""),
        so_str("pcg:"),
        so_str("pcg:\001\002\003\004\005\006\007\010\001\002\003\004\005\006\007"),
        so_str("pcg:\001\002\003\004\005\006\007\010\001\002\003\004\005\006\007\010\011"),
        so_str("pcx:\001\002\003\004\005\006\007\010\001\002\003\004\005\006\007\010"),
        so_str("PCG:\001\002\003\004\005\006\007\010\001\002\003\004\005\006\007\010"),
    };
    for (so_int i = 0; i < so_countof(bad); i++) {
        testing_row(t, i);
        rand_pcg p = new_pcg();
        testing_want_equal(t, rand_pcg_unmarshal_binary(&p, so_string_bytes(bad[i])), &rand_err_unmarshal_pcg);
        // p is unchanged.
        testing_want_equal(t, p.hi, 1);
        testing_want_equal(t, p.lo, 2);
    }
}

// --- Rand ---

static void test_plain(testing_t* t) {
    rand_pcg p1 = new_pcg(), p2 = new_pcg(), p3 = new_pcg(), p4 = new_pcg();
    rand_pcg p5 = new_pcg(), p6 = new_pcg(), p7 = new_pcg(), p8 = new_pcg();
    rand_rand r1 = rand_new(rand_pcg_as_source(&p1));
    rand_rand r2 = rand_new(rand_pcg_as_source(&p2));
    rand_rand r3 = rand_new(rand_pcg_as_source(&p3));
    rand_rand r4 = rand_new(rand_pcg_as_source(&p4));
    rand_rand r5 = rand_new(rand_pcg_as_source(&p5));
    rand_rand r6 = rand_new(rand_pcg_as_source(&p6));
    rand_rand r7 = rand_new(rand_pcg_as_source(&p7));
    rand_rand r8 = rand_new(rand_pcg_as_source(&p8));
    for (so_int i = 0; i < so_countof(plain_cases); i++) {
        testing_row(t, i);
        const plain_case* c = &plain_cases[i];
        testing_want_equal(t, rand_rand_uint64(&r1), c->u64);
        testing_want_equal(t, rand_rand_int64(&r2), c->i64);
        testing_want_equal(t, rand_rand_uint32(&r3), c->u32);
        testing_want_equal(t, rand_rand_int32(&r4), c->i32);
        testing_want_equal(t, f64_bits(rand_rand_float64(&r5)), c->f64);
        testing_want_equal(t, f32_bits(rand_rand_float32(&r6)), c->f32);
        // int and uint are word-sized, so they come from the uint64 value.
        testing_want_equal(t, rand_rand_uint(&r7), (so_uint)c->u64);
        testing_want_equal(t, rand_rand_int(&r8), (so_int)((so_uint)c->u64 << 1 >> 1));
    }
}

static void test_uint64n(testing_t* t) {
    rand_pcg p = new_pcg();
    rand_rand r = rand_new(rand_pcg_as_source(&p));
    for (so_int i = 0; i < so_countof(uint64n_cases); i++) {
        testing_row(t, i);
        testing_want_equal(t, rand_rand_uint64n(&r, uint64n_cases[i].n), uint64n_cases[i].want);
    }
}

static void test_int64n(testing_t* t) {
    rand_pcg p = new_pcg();
    rand_rand r = rand_new(rand_pcg_as_source(&p));
    for (so_int i = 0; i < so_countof(int64n_cases); i++) {
        testing_row(t, i);
        testing_want_equal(t, rand_rand_int64n(&r, int64n_cases[i].n), int64n_cases[i].want);
    }
}

static void test_uint32n(testing_t* t) {
    rand_pcg p = new_pcg();
    rand_rand r = rand_new(rand_pcg_as_source(&p));
    for (so_int i = 0; i < so_countof(uint32n_cases); i++) {
        testing_row(t, i);
        testing_want_equal(t, rand_rand_uint32n(&r, uint32n_cases[i].n), uint32n_cases[i].want);
    }
}

static void test_int32n(testing_t* t) {
    rand_pcg p = new_pcg();
    rand_rand r = rand_new(rand_pcg_as_source(&p));
    for (so_int i = 0; i < so_countof(int32n_cases); i++) {
        testing_row(t, i);
        testing_want_equal(t, rand_rand_int32n(&r, int32n_cases[i].n), int32n_cases[i].want);
    }
}

static void test_intn(testing_t* t) {
    rand_pcg p = new_pcg();
    rand_rand r = rand_new(rand_pcg_as_source(&p));
    for (so_int i = 0; i < so_countof(intn_cases); i++) {
        testing_row(t, i);
        testing_want_equal(t, rand_rand_intn(&r, intn_cases[i].n), (so_int)intn_cases[i].want);
    }
}

static void test_uintn(testing_t* t) {
    rand_pcg p = new_pcg();
    rand_rand r = rand_new(rand_pcg_as_source(&p));
    for (so_int i = 0; i < so_countof(uintn_cases); i++) {
        testing_row(t, i);
        testing_want_equal(t, rand_rand_uintn(&r, uintn_cases[i].n), (so_uint)uintn_cases[i].want);
    }
}

// The rejection loop of the bounded functions, with crafted source values.
// On a 32-bit target, the bounds below 2³² take the 32-bit path.
static void test_rejection(testing_t* t) {
    for (so_int i = 0; i < so_countof(seq_cases); i++) {
        testing_row(t, i);
        const seq_case* c = &seq_cases[i];
        seq s = {c->vals, so_countof(c->vals), 0};
        rand_rand r = rand_new((rand_source){&s, seq_uint64});
        testing_want_equal(t, rand_rand_uint64n(&r, c->n), c->want);
        testing_want_equal(t, s.used, c->used);
        if (c->n <= UINT32_MAX) {
            s.used = 0;
            testing_want_equal(t, rand_rand_uint32n(&r, (uint32_t)c->n), (uint32_t)c->want);
            testing_want_equal(t, s.used, c->used);
        }
    }
}

static void test_invalid_n(testing_t* t) {
    rand_pcg p = new_pcg();
    rand_rand r = rand_new(rand_pcg_as_source(&p));
    testing_want_panic(t, rand_rand_uint64n(&r, 0));
    testing_want_panic(t, rand_rand_uint32n(&r, 0));
    testing_want_panic(t, rand_rand_uintn(&r, 0));
    testing_want_panic(t, rand_rand_int64n(&r, 0));
    testing_want_panic(t, rand_rand_int64n(&r, -1));
    testing_want_panic(t, rand_rand_int32n(&r, 0));
    testing_want_panic(t, rand_rand_int32n(&r, INT32_MIN));
    testing_want_panic(t, rand_rand_intn(&r, 0));
    testing_want_panic(t, rand_rand_intn(&r, -5));
}

// --- Distributions ---

static void test_dist(testing_t* t) {
    rand_pcg p1 = new_pcg(), p2 = new_pcg();
    rand_rand r1 = rand_new(rand_pcg_as_source(&p1));
    rand_rand r2 = rand_new(rand_pcg_as_source(&p2));
    for (so_int i = 0; i < so_countof(dist_cases); i++) {
        testing_row(t, i);
        testing_want_equal(t, f64_bits(rand_rand_norm_float64(&r1)), dist_cases[i].norm);
        testing_want_equal(t, f64_bits(rand_rand_exp_float64(&r2)), dist_cases[i].exp);
    }
}

// The cases send the ziggurat into its slow paths, which call exp and log,
// with source values from Go (see gen/rand).
static void test_dist_slow(testing_t* t, const head_case* cases, so_int n, double (*f)(rand_rand*)) {
    for (so_int i = 0; i < n; i++) {
        testing_row(t, i);
        const head_case* c = &cases[i];
        seq s = {c->vals, c->used, 0};
        rand_rand r = rand_new((rand_source){&s, seq_uint64});
        testing_want_equal(t, f64_bits(f(&r)), c->want);
        testing_want_equal(t, s.used, c->used);
    }
}

static void test_norm_slow(testing_t* t) {
    test_dist_slow(t, norm_cases, so_countof(norm_cases), rand_rand_norm_float64);
}

static void test_exp_slow(testing_t* t) {
    test_dist_slow(t, exp_cases, so_countof(exp_cases), rand_rand_exp_float64);
}

static void test_tail(testing_t* t) {
    // A large j in strip 0 starts the tail, where the result comes from
    // log(rand_rand_float64) on u. For the normal, 0 as the second value
    // makes y infinite, so the loop ends at once. u comes from a PCG.
    rand_pcg p = rand_new_pcg(3, 4);
    for (so_int i = 0; i < so_countof(tail_cases); i++) {
        testing_row(t, i);
        const dist_case* c = &tail_cases[i];
        uint64_t u = rand_pcg_uint64(&p);
        uint64_t norm_vals[] = {0x7fffffff, u, 0};
        seq s = {norm_vals, so_countof(norm_vals), 0};
        rand_rand r = rand_new((rand_source){&s, seq_uint64});
        testing_want_equal(t, f64_bits(rand_rand_norm_float64(&r)), c->norm);
        uint64_t exp_vals[] = {0xffffffff, u};
        s = (seq){exp_vals, so_countof(exp_vals), 0};
        testing_want_equal(t, f64_bits(rand_rand_exp_float64(&r)), c->exp);
    }
}

// --- Top-level functions ---

static void test_top_level_range(testing_t* t) {
    for (so_int i = 0; i < 1000; i++) {
        testing_want_true(t, rand_int64() >= 0);
        testing_want_true(t, rand_int32() >= 0);
        testing_want_true(t, rand_int() >= 0);
        testing_want_true(t, rand_int64n(10) < 10);
        testing_want_true(t, rand_int64n(10) >= 0);
        testing_want_true(t, rand_uint64n(UINT64_C(1) << 40) < UINT64_C(1) << 40);
        testing_want_true(t, rand_int32n(7) < 7);
        testing_want_true(t, rand_int32n(7) >= 0);
        testing_want_true(t, rand_uint32n(1000) < 1000);
        testing_want_true(t, rand_intn(3) < 3);
        testing_want_true(t, rand_intn(3) >= 0);
        testing_want_true(t, rand_uintn(5) < 5);
        double f = rand_float64();
        testing_want_true(t, f >= 0.0 && f < 1.0);
        float g = rand_float32();
        testing_want_true(t, g >= 0.0f && g < 1.0f);
        double n = rand_norm_float64();
        testing_want_true(t, n == n);
        testing_want_true(t, rand_exp_float64() > 0.0);
    }
    testing_want_panic(t, rand_intn(0));
    testing_want_panic(t, rand_uint64n(0));
}

static void test_top_level_varies(testing_t* t) {
    // 1000 draws from [0,8) hit every value; uniform draws miss one with
    // probability below 8 * (7/8)^1000.
    bool seen[8] = {0};
    for (so_int i = 0; i < 1000; i++) seen[rand_intn(8)] = true;
    for (so_int i = 0; i < 8; i++) testing_want_true(t, seen[i]);

    uint64_t a = rand_uint64(), b = rand_uint64(), c = rand_uint32();
    testing_want_true(t, a != b || b != c);
    (void)rand_uint();
}

static const testing_test tests[] = {
    {"pcg", test_pcg},
    {"pcg_zero", test_pcg_zero},
    {"pcg_seed", test_pcg_seed},
    {"pcg_marshal", test_pcg_marshal},
    {"pcg_append", test_pcg_append},
    {"pcg_unmarshal_invalid", test_pcg_unmarshal_invalid},
    {"plain", test_plain},
    {"uint64n", test_uint64n},
    {"int64n", test_int64n},
    {"uint32n", test_uint32n},
    {"int32n", test_int32n},
    {"intn", test_intn},
    {"uintn", test_uintn},
    {"rejection", test_rejection},
    {"invalid_n", test_invalid_n},
    {"dist", test_dist},
    {"norm_slow", test_norm_slow},
    {"exp_slow", test_exp_slow},
    {"tail", test_tail},
    {"top_level_range", test_top_level_range},
    {"top_level_varies", test_top_level_varies},
};

const testing_suite rand_tests = {"rand", tests, so_countof(tests)};
