// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Floating-point conversions, ported from Go 1.27's strconv.
//
// Parsing reads a decimal mantissa of up to 19 digits and an exponent, then
// tries exact float arithmetic, then unrounded scaling (uscale), and falls
// back to a multiprecision decimal for long inputs that uscale cannot decide.
//
// Formatting uses unrounded scaling for the shortest representation and for
// up to 18 digits, and the multiprecision decimal otherwise.
//
// For unrounded scaling, see https://research.swtch.com/fp.

#include <float.h>
#include "so/strconv/strconv.h"
#include "so/bits/bits.h"

// Float arithmetic in atof*_exact must round to the type's own precision.
#if defined(FLT_EVAL_METHOD) && FLT_EVAL_METHOD != 0
#error "strconv: requires FLT_EVAL_METHOD == 0 (use SSE2 on x86)"
#endif

bool strconv_underscore_ok(so_string s);  // in strconv.c

static inline so_byte lower(so_byte c) {
    return c | ('x' - 'X');
}

static inline int imin(int a, int b) {
    return a < b ? a : b;
}

static inline so_int smin(so_int a, so_int b) {
    return a < b ? a : b;
}

static inline so_int smax(so_int a, so_int b) {
    return a > b ? a : b;
}

// --- Float layout ---

typedef struct {
    int mantbits;
    int expbits;
    int bias;
    int min_exp;  // smallest e for m * 2^e with m left-justified in 64 bits
} float_info;

static const float_info float32_info = {23, 8, -127, -189};
static const float_info float64_info = {52, 11, -1023, -1085};

static inline double float64_frombits(uint64_t b) {
    double f;
    memcpy(&f, &b, sizeof(f));
    return f;
}

static inline float float32_frombits(uint32_t b) {
    float f;
    memcpy(&f, &b, sizeof(f));
    return f;
}

static inline uint64_t float64_bits(double f) {
    uint64_t b;
    memcpy(&b, &f, sizeof(b));
    return b;
}

static inline uint32_t float32_bits(float f) {
    uint32_t b;
    memcpy(&b, &f, sizeof(b));
    return b;
}

// --- Unrounded scaling ---

// pow10_tab holds 128-bit mantissas of powers of 10, from 1e-348 to 1e347.
// Each entry {hi, lo} represents hi<<64 - lo, scaled so that the high bit is
// always set.
static const struct {
    uint64_t hi, lo;
} pow10_tab[] = {
#include "so/strconv/pow10tab.inc"
};
enum { pow10_min = -348 };

// uint64_pow10[x] is 10^x.
static const uint64_t uint64_pow10[] = {
    1u,
    10u,
    100u,
    1000u,
    10000u,
    100000u,
    1000000u,
    10000000u,
    100000000u,
    1000000000u,
    10000000000u,
    100000000000u,
    1000000000000u,
    10000000000000u,
    100000000000000u,
    1000000000000000u,
    10000000000000000u,
    100000000000000000u,
    1000000000000000000u,
    10000000000000000000u,
};

// An unrounded value is x scaled by 4, with the low bit set if any lower
// bits were discarded ("sticky").
typedef uint64_t unrounded;

static inline uint64_t un_floor(unrounded u) {
    return u >> 2;
}

static inline uint64_t un_round(unrounded u) {
    return (u + 1 + ((u >> 2) & 1)) >> 2;
}

static inline uint64_t un_ceil(unrounded u) {
    return (u + 3) >> 2;
}

static inline unrounded un_div(unrounded u, uint64_t d) {
    return (u / d) | (u & 1) | (u % d != 0);
}

// unmin returns the minimum unrounded that rounds to x.
static inline unrounded unmin(uint64_t x) {
    return (x << 2) - 2;
}

// log10_pow2(x) returns ⌊log₁₀ 2^x⌋ = ⌊x * log₁₀ 2⌋.
static inline int log10_pow2(int x) {
    // log₁₀ 2 ≈ 0.30102999566 ≈ 78913 / 2^18
    return (x * 78913) >> 18;
}

// log2_pow10(x) returns ⌊log₂ 10^x⌋ = ⌊x * log₂ 10⌋.
static inline int log2_pow10(int x) {
    // log₂ 10 ≈ 3.32192809489 ≈ 108853 / 2^15
    return (x * 108853) >> 15;
}

// skewed computes the skewed footprint of m * 2^e,
// which is ⌊log₁₀ 3/4 * 2^e⌋ = ⌊e*(log₁₀ 2)-(log₁₀ 4/3)⌋.
static inline int skewed(int e) {
    return (e * 631305 - 261663) >> 21;
}

// A scaler holds derived scaling constants for a given e, p pair.
typedef struct {
    uint64_t hi, lo;
    int s;
} scaler;

// prescale returns the scaling constants for e, p. The caller is responsible
// for either avoiding e, p pairs that cause s < 0 or s >= 64, or else
// handling those cases before passing the result to uscale. In practice,
// s >= 64 can only happen for parsing and is picked off at those call sites.
static inline scaler prescale(int e, int p) {
    return (scaler){pow10_tab[p - pow10_min].hi, pow10_tab[p - pow10_min].lo,
                    -(e + log2_pow10(p) + 3)};
}

// uscale returns unround(x * 2^e * 10^p) for the e, p of c. The caller must
// have left-justified x so its high bit is set.
static unrounded uscale(uint64_t x, const scaler* c) {
    uint64_t mid;
    uint64_t hi = bits_mul64(x, c->hi, &mid);
    int s = c->s & 63;
    if (hi >> s << s != hi) return (hi >> s) | 1;
    uint64_t mid2 = bits_mul64(x, c->lo, NULL);
    hi -= mid < mid2;
    return (hi >> s) | (mid - mid2 > 1);
}

// fixed_width_float returns the n-digit decimal form of f = m * 2^e as
// d * 10^p, storing p. n can be at most 18. If fmt == 'f', then n is a
// conservative estimate of the number of digits, and digits are discarded
// to match prec.
static uint64_t fixed_width_float(uint64_t m, int e, int n, so_int prec, char fmt, int* pout) {
    int p = n - 1 - log10_pow2(e + 63);
    scaler pre = prescale(e, p);
    unrounded u = uscale(m, &pre);
    if (u >= unmin(uint64_pow10[n])) {
        u = un_div(u, 10);
        p--;
    }
    if (fmt == 'f') {
        while (p > prec) {
            u = un_div(u, 10);
            p--;
        }
    }
    *pout = -p;
    return un_round(u);
}

// short_float computes the shortest formatting of f = m * 2^e (with m
// left-justified) as d * 10^p, storing p, using as few digits as possible
// that still round trip back to f.
static uint64_t short_float(const float_info* flt, uint64_t m, int e, int* pout) {
    int z = 63 - flt->mantbits;
    int p;
    uint64_t lo, hi;
    if (m == (uint64_t)1 << 63 && e > flt->min_exp) {
        // Power of two: the gap below is half the gap above.
        p = -skewed(e + z);
        lo = m - ((uint64_t)1 << (z - 2));  // m - 1/4 * 2^(e+z)
        hi = m + ((uint64_t)1 << (z - 1));  // m + 1/2 * 2^(e+z)
    } else {
        if (e < flt->min_exp) z += flt->min_exp - e;  // subnormal
        p = -log10_pow2(e + z);
        lo = m - ((uint64_t)1 << (z - 1));  // m - 1/2 * 2^(e+z)
        hi = m + ((uint64_t)1 << (z - 1));  // m + 1/2 * 2^(e+z)
    }
    int odd = (int)(m >> z) & 1;

    scaler pre = prescale(e, p);
    uint64_t dmin = un_ceil(uscale(lo, &pre) + odd);
    uint64_t dmax = un_floor(uscale(hi, &pre) - odd);

    uint64_t d = dmax / 10;
    if (d * 10 >= dmin) {
        *pout = -(p - 1);
        return d;
    }
    d = dmin;
    if (d < dmax) d = un_round(uscale(m, &pre));
    *pout = -p;
    return d;
}

// parse_float64 rounds d * 10^p to the nearest float64 and returns its bits.
// d can have at most 19 digits. It returns strconv_err_range if the result
// rounds to infinity.
static uint64_t parse_float64(uint64_t d, int p, uint64_t sign, so_error** err) {
    int b = (int)bits_len64(d);
    int e = imin(1074, 53 - b - log2_pow10(p));
    scaler pre = prescale(e - (64 - b), p);
    if (pre.s >= 64) return sign;
    unrounded u = uscale(d << (64 - b), &pre);

    // Branch-free: if u.round() >= 1<<53 { u = u.rsh(1); e-- }.
    int s = u >= unmin((uint64_t)1 << 53);
    u = (u >> s) | (u & 1);
    e -= s;

    uint64_t m = sign | un_round(u);
    if ((m & ((uint64_t)1 << 52)) == 0) return m;  // subnormal
    if (-e >= 0x7FF - 1075) {
        *err = &strconv_err_range;
        return (m & ((uint64_t)1 << 63)) | (uint64_t)0x7FF << 52;
    }
    return (m & ~((uint64_t)1 << 52)) | (uint64_t)(1075 - e) << 52;
}

// parse_float32 is like parse_float64 but for float32.
static uint32_t parse_float32(uint64_t d, int p, uint32_t sign, so_error** err) {
    int b = (int)bits_len64(d);
    int e = imin(149, 24 - b - log2_pow10(p));
    scaler pre = prescale(e - (64 - b), p);
    if (pre.s >= 64) return sign;
    unrounded u = uscale(d << (64 - b), &pre);

    // Branch-free: if u.round() >= 1<<24 { u = u.rsh(1); e-- }.
    int s = u >= unmin((uint64_t)1 << 24);
    u = (u >> s) | (u & 1);
    e -= s;

    uint32_t m = sign | (uint32_t)un_round(u);
    if ((m & ((uint32_t)1 << 23)) == 0) return m;  // subnormal
    if (-e >= 0xFF - 150) {
        *err = &strconv_err_range;
        return (m & ((uint32_t)1 << 31)) | (uint32_t)0xFF << 23;
    }
    return (m & ~((uint32_t)1 << 23)) | (uint32_t)(150 - e) << 23;
}

// --- Multiprecision decimal ---

typedef struct {
    so_byte d[800];  // digits, big-endian representation
    so_int nd;       // number of digits used
    so_int dp;       // decimal point
    bool neg;        // negative flag
    bool trunc;      // discarded nonzero digits beyond d[:nd]
} decimal;

// Maximum shift that we can do in one pass without overflow.
// A uint64_t has to be able to accommodate 9<<k.
enum { max_shift = 64 - 4 };

// decimal_trim trims trailing zeros from a. (They are meaningless; the
// decimal point is tracked independent of the number of digits.)
static void decimal_trim(decimal* a) {
    while (a->nd > 0 && a->d[a->nd - 1] == '0') a->nd--;
    if (a->nd == 0) a->dp = 0;
}

// decimal_assign sets a to v.
static void decimal_assign(decimal* a, uint64_t v) {
    so_byte buf[24];

    // Write reversed decimal in buf.
    so_int n = 0;
    while (v > 0) {
        uint64_t v1 = v / 10;
        buf[n++] = (so_byte)(v - 10 * v1 + '0');
        v = v1;
    }

    // Reverse again to produce forward decimal in a.d.
    a->nd = 0;
    for (n--; n >= 0; n--) a->d[a->nd++] = buf[n];
    a->dp = a->nd;
    decimal_trim(a);
}

// right_shift divides a by 2^k, for k <= max_shift.
static void right_shift(decimal* a, int k) {
    so_int r = 0;  // read pointer
    so_int w = 0;  // write pointer

    // Pick up enough leading digits to cover first shift.
    uint64_t n = 0;
    for (; n >> k == 0; r++) {
        if (r >= a->nd) {
            if (n == 0) {
                // a == 0; shouldn't get here, but handle anyway.
                a->nd = 0;
                return;
            }
            while (n >> k == 0) {
                n *= 10;
                r++;
            }
            break;
        }
        n = n * 10 + a->d[r] - '0';
    }
    a->dp -= r - 1;

    uint64_t mask = ((uint64_t)1 << k) - 1;

    // Pick up a digit, put down a digit.
    for (; r < a->nd; r++) {
        uint64_t c = a->d[r];
        uint64_t dig = n >> k;
        n &= mask;
        a->d[w++] = (so_byte)(dig + '0');
        n = n * 10 + c - '0';
    }

    // Put down extra digits.
    while (n > 0) {
        uint64_t dig = n >> k;
        n &= mask;
        if (w < so_countof(a->d)) {
            a->d[w++] = (so_byte)(dig + '0');
        } else if (dig > 0) {
            a->trunc = true;
        }
        n *= 10;
    }

    a->nd = w;
    decimal_trim(a);
}

// Cheat sheet for left shift: table indexed by shift count giving number of
// new digits that will be introduced by that shift.
//
// For example, leftcheats[4] = {2, "625"}. That means that if we are
// shifting by 4 (multiplying by 16), it will add 2 digits when the string
// prefix is "625" through "999", and one fewer digit if the string prefix is
// "000" through "624".
//
// Credit for this trick goes to Ken.
static const struct {
    int delta;           // number of new digits
    const char* cutoff;  // minus one digit if original < a.
} leftcheats[] = {
    // Leading digits of 1/2^i = 5^i.
    {0, ""},
    {1, "5"},                                            // * 2
    {1, "25"},                                           // * 4
    {1, "125"},                                          // * 8
    {2, "625"},                                          // * 16
    {2, "3125"},                                         // * 32
    {2, "15625"},                                        // * 64
    {3, "78125"},                                        // * 128
    {3, "390625"},                                       // * 256
    {3, "1953125"},                                      // * 512
    {4, "9765625"},                                      // * 1024
    {4, "48828125"},                                     // * 2048
    {4, "244140625"},                                    // * 4096
    {4, "1220703125"},                                   // * 8192
    {5, "6103515625"},                                   // * 16384
    {5, "30517578125"},                                  // * 32768
    {5, "152587890625"},                                 // * 65536
    {6, "762939453125"},                                 // * 131072
    {6, "3814697265625"},                                // * 262144
    {6, "19073486328125"},                               // * 524288
    {7, "95367431640625"},                               // * 1048576
    {7, "476837158203125"},                              // * 2097152
    {7, "2384185791015625"},                             // * 4194304
    {7, "11920928955078125"},                            // * 8388608
    {8, "59604644775390625"},                            // * 16777216
    {8, "298023223876953125"},                           // * 33554432
    {8, "1490116119384765625"},                          // * 67108864
    {9, "7450580596923828125"},                          // * 134217728
    {9, "37252902984619140625"},                         // * 268435456
    {9, "186264514923095703125"},                        // * 536870912
    {10, "931322574615478515625"},                       // * 1073741824
    {10, "4656612873077392578125"},                      // * 2147483648
    {10, "23283064365386962890625"},                     // * 4294967296
    {10, "116415321826934814453125"},                    // * 8589934592
    {11, "582076609134674072265625"},                    // * 17179869184
    {11, "2910383045673370361328125"},                   // * 34359738368
    {11, "14551915228366851806640625"},                  // * 68719476736
    {12, "72759576141834259033203125"},                  // * 137438953472
    {12, "363797880709171295166015625"},                 // * 274877906944
    {12, "1818989403545856475830078125"},                // * 549755813888
    {13, "9094947017729282379150390625"},                // * 1099511627776
    {13, "45474735088646411895751953125"},               // * 2199023255552
    {13, "227373675443232059478759765625"},              // * 4398046511104
    {13, "1136868377216160297393798828125"},             // * 8796093022208
    {14, "5684341886080801486968994140625"},             // * 17592186044416
    {14, "28421709430404007434844970703125"},            // * 35184372088832
    {14, "142108547152020037174224853515625"},           // * 70368744177664
    {15, "710542735760100185871124267578125"},           // * 140737488355328
    {15, "3552713678800500929355621337890625"},          // * 281474976710656
    {15, "17763568394002504646778106689453125"},         // * 562949953421312
    {16, "88817841970012523233890533447265625"},         // * 1125899906842624
    {16, "444089209850062616169452667236328125"},        // * 2251799813685248
    {16, "2220446049250313080847263336181640625"},       // * 4503599627370496
    {16, "11102230246251565404236316680908203125"},      // * 9007199254740992
    {17, "55511151231257827021181583404541015625"},      // * 18014398509481984
    {17, "277555756156289135105907917022705078125"},     // * 36028797018963968
    {17, "1387778780781445675529539585113525390625"},    // * 72057594037927936
    {18, "6938893903907228377647697925567626953125"},    // * 144115188075855872
    {18, "34694469519536141888238489627838134765625"},   // * 288230376151711744
    {18, "173472347597680709441192448139190673828125"},  // * 576460752303423488
    {19, "867361737988403547205962240695953369140625"},  // * 1152921504606846976
};

// prefix_is_less_than reports whether the leading prefix of b[:n] is
// lexicographically less than s.
static bool prefix_is_less_than(const so_byte* b, so_int n, const char* s) {
    for (so_int i = 0; s[i] != 0; i++) {
        if (i >= n) return true;
        if (b[i] != (so_byte)s[i]) return b[i] < (so_byte)s[i];
    }
    return false;
}

// left_shift multiplies a by 2^k, for k <= max_shift.
static void left_shift(decimal* a, int k) {
    so_int delta = leftcheats[k].delta;
    if (prefix_is_less_than(a->d, a->nd, leftcheats[k].cutoff)) delta--;

    so_int r = a->nd;          // read index
    so_int w = a->nd + delta;  // write index

    // Pick up a digit, put down a digit.
    uint64_t n = 0;
    for (r--; r >= 0; r--) {
        n += (uint64_t)(a->d[r] - '0') << k;
        uint64_t quo = n / 10;
        uint64_t rem = n - 10 * quo;
        w--;
        if (w < so_countof(a->d)) {
            a->d[w] = (so_byte)(rem + '0');
        } else if (rem != 0) {
            a->trunc = true;
        }
        n = quo;
    }

    // Put down extra digits.
    while (n > 0) {
        uint64_t quo = n / 10;
        uint64_t rem = n - 10 * quo;
        w--;
        if (w < so_countof(a->d)) {
            a->d[w] = (so_byte)(rem + '0');
        } else if (rem != 0) {
            a->trunc = true;
        }
        n = quo;
    }

    a->nd += delta;
    if (a->nd >= so_countof(a->d)) a->nd = so_countof(a->d);
    a->dp += delta;
    decimal_trim(a);
}

// decimal_shift multiplies a by 2^k (k > 0) or divides it by 2^-k (k < 0).
static void decimal_shift(decimal* a, so_int k) {
    if (a->nd == 0) return;  // nothing to do: a == 0
    if (k > 0) {
        for (; k > max_shift; k -= max_shift) left_shift(a, max_shift);
        left_shift(a, (int)k);
    } else if (k < 0) {
        for (; k < -max_shift; k += max_shift) right_shift(a, max_shift);
        right_shift(a, (int)-k);
    }
}

// should_round_up reports whether a should be rounded up when chopped at
// nd digits.
static bool should_round_up(const decimal* a, so_int nd) {
    if (nd < 0 || nd >= a->nd) return false;
    if (a->d[nd] == '5' && nd + 1 == a->nd) {  // exactly halfway - round to even
        // If we truncated, a little higher than what's recorded - always round up.
        if (a->trunc) return true;
        return nd > 0 && (a->d[nd - 1] - '0') % 2 != 0;
    }
    // Not halfway - digit tells all.
    return a->d[nd] >= '5';
}

// decimal_round rounds a to nd digits (or fewer). If nd is zero, it means
// we're rounding just to the left of the digits, as in 0.09 -> 0.1.
static void decimal_round(decimal* a, so_int nd) {
    if (nd < 0 || nd >= a->nd) return;
    if (!should_round_up(a, nd)) {
        // Round down.
        a->nd = nd;
        decimal_trim(a);
        return;
    }
    // Round up.
    for (so_int i = nd - 1; i >= 0; i--) {
        if (a->d[i] < '9') {  // can stop after this digit
            a->d[i]++;
            a->nd = i + 1;
            return;
        }
    }
    // Number is all 9s. Change to single 1 with adjusted decimal point.
    a->d[0] = '1';
    a->nd = 1;
    a->dp++;
}

// decimal_rounded_integer extracts the integer part of a, rounded
// appropriately. No guarantees about overflow.
static uint64_t decimal_rounded_integer(const decimal* a) {
    if (a->dp > 20) return UINT64_MAX;
    so_int i = 0;
    uint64_t n = 0;
    for (; i < a->dp && i < a->nd; i++) n = n * 10 + (a->d[i] - '0');
    for (; i < a->dp; i++) n *= 10;
    if (should_round_up(a, a->dp)) n++;
    return n;
}

// decimal_set sets b to the decimal number in s, which readFloat has
// already validated, and reports whether s is well-formed.
static bool decimal_set(decimal* b, so_string s) {
    so_int i = 0;
    b->nd = 0;
    b->dp = 0;
    b->neg = false;
    b->trunc = false;

    // Optional sign.
    if (i >= s.len) return false;
    if (s.data[i] == '+') {
        i++;
    } else if (s.data[i] == '-') {
        i++;
        b->neg = true;
    }

    // Digits.
    bool sawdot = false;
    bool sawdigits = false;
    for (; i < s.len; i++) {
        so_byte c = s.data[i];
        if (c == '_') continue;  // readFloat already checked underscores
        if (c == '.') {
            if (sawdot) return false;
            sawdot = true;
            b->dp = b->nd;
            continue;
        }
        if ('0' <= c && c <= '9') {
            sawdigits = true;
            if (c == '0' && b->nd == 0) {  // ignore leading zeros
                b->dp--;
                continue;
            }
            if (b->nd < so_countof(b->d)) {
                b->d[b->nd++] = c;
            } else if (c != '0') {
                b->trunc = true;
            }
            continue;
        }
        break;
    }
    if (!sawdigits) return false;
    if (!sawdot) b->dp = b->nd;

    // Optional exponent moves decimal point. If we read a very large, very
    // long number, just be sure to move the decimal point by a lot (say,
    // 100000). It doesn't matter if it's not the exact number.
    if (i < s.len && lower(s.data[i]) == 'e') {
        i++;
        if (i >= s.len) return false;
        so_int esign = 1;
        if (s.data[i] == '+') {
            i++;
        } else if (s.data[i] == '-') {
            i++;
            esign = -1;
        }
        if (i >= s.len || s.data[i] < '0' || s.data[i] > '9') return false;
        so_int e = 0;
        for (; i < s.len && (('0' <= s.data[i] && s.data[i] <= '9') || s.data[i] == '_'); i++) {
            if (s.data[i] == '_') continue;  // readFloat already checked underscores
            if (e < 10000) e = e * 10 + s.data[i] - '0';
        }
        b->dp += e * esign;
    }

    return i == s.len;
}

// Decimal power of ten to binary power of two.
static const int powtab[] = {1, 3, 6, 9, 13, 16, 19, 23, 26};

// decimal_float_bits converts d to the bits of the nearest float of the
// given layout. It reports overflow to ±Inf in overflow.
static uint64_t decimal_float_bits(decimal* d, const float_info* flt, bool* overflow) {
    so_int exp = 0;
    uint64_t mant = 0;
    *overflow = false;

    if (d->nd == 0) {
        // Zero is always a special case.
        exp = flt->bias;
        goto out;
    }

    // Obvious overflow/underflow. These bounds are for 64-bit floats.
    if (d->dp > 310) goto overflow;
    if (d->dp < -330) {
        // Zero.
        exp = flt->bias;
        goto out;
    }

    // Scale by powers of two until in range [0.5, 1.0).
    while (d->dp > 0) {
        int n = d->dp >= so_countof(powtab) ? 27 : powtab[d->dp];
        decimal_shift(d, -n);
        exp += n;
    }
    while (d->dp < 0 || (d->dp == 0 && d->d[0] < '5')) {
        int n = -d->dp >= so_countof(powtab) ? 27 : powtab[-d->dp];
        decimal_shift(d, n);
        exp -= n;
    }

    // Our range is [0.5,1) but floating point range is [1,2).
    exp--;

    // Minimum representable exponent is flt->bias+1. If the exponent is
    // smaller, move it up and adjust d accordingly.
    if (exp < flt->bias + 1) {
        so_int n = flt->bias + 1 - exp;
        decimal_shift(d, -n);
        exp += n;
    }

    if (exp - flt->bias >= (1 << flt->expbits) - 1) goto overflow;

    // Extract 1+flt->mantbits bits.
    decimal_shift(d, 1 + flt->mantbits);
    mant = decimal_rounded_integer(d);

    // Rounding might have added a bit; shift down.
    if (mant == (uint64_t)2 << flt->mantbits) {
        mant >>= 1;
        exp++;
        if (exp - flt->bias >= (1 << flt->expbits) - 1) goto overflow;
    }

    // Denormalized?
    if ((mant & ((uint64_t)1 << flt->mantbits)) == 0) exp = flt->bias;
    goto out;

overflow:
    // ±Inf
    mant = 0;
    exp = (1 << flt->expbits) - 1 + flt->bias;
    *overflow = true;

out:;
    // Assemble bits.
    uint64_t bits = mant & (((uint64_t)1 << flt->mantbits) - 1);
    bits |= (uint64_t)((exp - flt->bias) & ((1 << flt->expbits) - 1)) << flt->mantbits;
    if (d->neg) bits |= (uint64_t)1 << flt->mantbits << flt->expbits;
    return bits;
}

// --- Parsing ---

// prefix_len_ignore_case returns the length of the common prefix of s and
// prefix, with the character case of s ignored. The prefix argument must be
// all lower-case.
static so_int prefix_len_ignore_case(so_string s, const char* prefix) {
    so_int i = 0;
    for (; i < s.len && prefix[i] != 0; i++) {
        so_byte c = s.data[i];
        if ('A' <= c && c <= 'Z') c += 'a' - 'A';
        if (c != (so_byte)prefix[i]) return i;
    }
    return i;
}

// special parses the possibly signed floating-point representations inf,
// infinity, and NaN (ignoring case) at the start of s. If found, it stores
// the value in f and returns the length of the representation; otherwise
// it returns 0.
static so_int special(so_string s, double* f) {
    if (s.len == 0) return 0;
    so_byte c = s.data[0];
    if (c == 'n' || c == 'N') {
        if (prefix_len_ignore_case(s, "nan") != 3) return 0;
        *f = float64_frombits(0x7FF8000000000001u);
        return 3;
    }
    so_int nsign = 0;
    if (c == '+' || c == '-') {
        nsign = 1;
        s = so_string_slice(s, 1, s.len);
    } else if (c != 'i' && c != 'I') {
        return 0;
    }
    so_int n = prefix_len_ignore_case(s, "infinity");
    // Anything longer than "inf" is ok, but if we don't have "infinity",
    // only consume "inf".
    if (3 < n && n < 8) n = 3;
    if (n != 3 && n != 8) return 0;
    *f = float64_frombits(c == '-' ? 0xFFF0000000000000u : 0x7FF0000000000000u);
    return nsign + n;
}

// float_parts is a decimal or hexadecimal mantissa and exponent read
// from a float string representation.
typedef struct {
    uint64_t mantissa;
    so_int exp;
    bool neg, trunc, hex;
} float_parts;

// read_float reads a decimal or hexadecimal mantissa and exponent from the
// start of s into r. The number may be followed by other characters. It
// returns the number of bytes consumed, or -1 if the number is invalid.
static so_int read_float(so_string s, float_parts* r) {
    *r = (float_parts){0};
    bool underscores = false;
    so_int i = 0;

    // Optional sign.
    if (i >= s.len) return -1;
    if (s.data[i] == '+') {
        i++;
    } else if (s.data[i] == '-') {
        i++;
        r->neg = true;
    }

    // Digits.
    uint64_t base = 10;
    so_int max_mant_digits = 19;  // 10^19 fits in uint64_t
    so_byte exp_char = 'e';
    if (i + 2 < s.len && s.data[i] == '0' && lower(s.data[i + 1]) == 'x') {
        base = 16;
        max_mant_digits = 16;  // 16^16 fits in uint64_t
        i += 2;
        exp_char = 'p';
        r->hex = true;
    }
    bool sawdot = false;
    bool sawdigits = false;
    so_int nd = 0;
    so_int nd_mant = 0;
    so_int dp = 0;
    for (; i < s.len; i++) {
        so_byte c = s.data[i];
        if (c == '_') {
            underscores = true;
            continue;
        }
        if (c == '.') {
            if (sawdot) break;
            sawdot = true;
            dp = nd;
            continue;
        }
        if ('0' <= c && c <= '9') {
            sawdigits = true;
            if (c == '0' && nd == 0) {  // ignore leading zeros
                dp--;
                continue;
            }
            nd++;
            if (nd_mant < max_mant_digits) {
                r->mantissa = r->mantissa * base + (c - '0');
                nd_mant++;
            } else if (c != '0') {
                r->trunc = true;
            }
            continue;
        }
        if (base == 16 && 'a' <= lower(c) && lower(c) <= 'f') {
            sawdigits = true;
            nd++;
            if (nd_mant < max_mant_digits) {
                r->mantissa = r->mantissa * 16 + (lower(c) - 'a' + 10);
                nd_mant++;
            } else {
                r->trunc = true;
            }
            continue;
        }
        break;
    }
    if (!sawdigits) return -1;
    if (!sawdot) dp = nd;

    if (base == 16) {
        dp *= 4;
        nd_mant *= 4;
    }

    // Optional exponent moves decimal point. If we read a very large, very
    // long number, just be sure to move the decimal point by a lot (say,
    // 100000). It doesn't matter if it's not the exact number.
    if (i < s.len && lower(s.data[i]) == exp_char) {
        i++;
        if (i >= s.len) return -1;
        so_int esign = 1;
        if (s.data[i] == '+') {
            i++;
        } else if (s.data[i] == '-') {
            i++;
            esign = -1;
        }
        if (i >= s.len || s.data[i] < '0' || s.data[i] > '9') return -1;
        so_int e = 0;
        for (; i < s.len && (('0' <= s.data[i] && s.data[i] <= '9') || s.data[i] == '_'); i++) {
            if (s.data[i] == '_') {
                underscores = true;
                continue;
            }
            if (e < 10000) e = e * 10 + s.data[i] - '0';
        }
        dp += e * esign;
    } else if (base == 16) {
        return -1;  // must have exponent
    }

    if (r->mantissa != 0) r->exp = dp - nd_mant;

    if (underscores && !strconv_underscore_ok(so_string_slice(s, 0, i))) return -1;
    return i;
}

// atof_hex converts the parsed hex floating-point parts to the bits of the
// nearest float of the given layout. If trunc is set, trailing non-zero bits
// have been omitted from the mantissa.
static uint64_t atof_hex(const float_info* flt, const float_parts* r, so_error** err) {
    uint64_t mantissa = r->mantissa;
    so_int exp = r->exp;
    so_int max_exp = (1 << flt->expbits) + flt->bias - 2;
    so_int min_exp = flt->bias + 1;
    exp += flt->mantbits;  // mantissa now implicitly divided by 2^mantbits.

    // Shift mantissa and exponent to bring representation into float range.
    // Eventually we want a mantissa with a leading 1-bit followed by mantbits
    // other bits. For rounding, we need two more, where the bottom bit
    // represents whether that bit or any later bit was non-zero. (If the
    // mantissa has already lost non-zero bits, trunc is set, and we OR in a
    // 1 below after shifting left appropriately.)
    while (mantissa != 0 && mantissa >> (flt->mantbits + 2) == 0) {
        mantissa <<= 1;
        exp--;
    }
    if (r->trunc) mantissa |= 1;
    while (mantissa >> (1 + flt->mantbits + 2) != 0) {
        mantissa = (mantissa >> 1) | (mantissa & 1);
        exp++;
    }

    // If exponent is too negative, denormalize in hopes of making it
    // representable. (The -2 is for the rounding bits.)
    while (mantissa > 1 && exp < min_exp - 2) {
        mantissa = (mantissa >> 1) | (mantissa & 1);
        exp++;
    }

    // Round using two bottom bits.
    uint64_t round = mantissa & 3;
    mantissa >>= 2;
    round |= mantissa & 1;  // round to even (round up if mantissa is odd)
    exp += 2;
    if (round == 3) {
        mantissa++;
        if (mantissa == (uint64_t)1 << (1 + flt->mantbits)) {
            mantissa >>= 1;
            exp++;
        }
    }

    if (mantissa >> flt->mantbits == 0) exp = flt->bias;  // denormal or zero
    if (exp > max_exp) {
        // Infinity and range error.
        mantissa = (uint64_t)1 << flt->mantbits;
        exp = max_exp + 1;
        *err = &strconv_err_range;
    }

    uint64_t bits = mantissa & (((uint64_t)1 << flt->mantbits) - 1);
    bits |= (uint64_t)((exp - flt->bias) & ((1 << flt->expbits) - 1)) << flt->mantbits;
    if (r->neg) bits |= (uint64_t)1 << flt->mantbits << flt->expbits;
    return bits;
}

// Exact powers of 10.
static const double float64_pow10[] = {
    1e0,
    1e1,
    1e2,
    1e3,
    1e4,
    1e5,
    1e6,
    1e7,
    1e8,
    1e9,
    1e10,
    1e11,
    1e12,
    1e13,
    1e14,
    1e15,
    1e16,
    1e17,
    1e18,
    1e19,
    1e20,
    1e21,
    1e22,
};
static const float float32_pow10[] = {1e0f, 1e1f, 1e2f, 1e3f, 1e4f, 1e5f,
                                      1e6f, 1e7f, 1e8f, 1e9f, 1e10f};

// atof64_exact computes mantissa*10^exp exactly in float64 arithmetic if
// possible, and reports whether it did. Three common cases:
//   - value is exact integer;
//   - value is exact integer * exact power of ten;
//   - value is exact integer / exact power of ten.
// These all produce potentially inexact but correctly rounded answers.
static bool atof64_exact(uint64_t mantissa, so_int exp, bool neg, double* f) {
    if (mantissa >> float64_info.mantbits != 0) return false;
    double x = (double)mantissa;
    if (neg) x = -x;
    if (exp == 0) {
        // An integer.
        *f = x;
        return true;
    }
    // Exact integers are <= 10^15. Exact powers of ten are <= 10^22.
    if (exp > 0 && exp <= 15 + 22) {  // int * 10^k
        // If exponent is big but number of digits is not,
        // can move a few zeros into the integer part.
        if (exp > 22) {
            x *= float64_pow10[exp - 22];
            exp = 22;
        }
        if (x > 1e15 || x < -1e15) return false;  // the exponent was really too large
        *f = x * float64_pow10[exp];
        return true;
    }
    if (exp < 0 && exp >= -22) {  // int / 10^k
        *f = x / float64_pow10[-exp];
        return true;
    }
    return false;
}

// atof32_exact is like atof64_exact but for float32.
static bool atof32_exact(uint64_t mantissa, so_int exp, bool neg, float* f) {
    if (mantissa >> float32_info.mantbits != 0) return false;
    float x = (float)mantissa;
    if (neg) x = -x;
    if (exp == 0) {
        *f = x;
        return true;
    }
    // Exact integers are <= 10^7. Exact powers of ten are <= 10^10.
    if (exp > 0 && exp <= 7 + 10) {  // int * 10^k
        if (exp > 10) {
            x *= float32_pow10[exp - 10];
            exp = 10;
        }
        if (x > 1e7f || x < -1e7f) return false;
        *f = x * float32_pow10[exp];
        return true;
    }
    if (exp < 0 && exp >= -10) {  // int / 10^k
        *f = x / float32_pow10[-exp];
        return true;
    }
    return false;
}

// atof64 parses a float64 from the start of s into f and stores the number
// of bytes consumed in n.
static so_error* atof64(so_string s, double* f, so_int* n) {
    *f = 0;
    if ((*n = special(s, f)) > 0) return NULL;

    float_parts r;
    if ((*n = read_float(s, &r)) < 0) return &strconv_err_syntax;

    so_error* err = NULL;
    if (r.hex) {
        *f = float64_frombits(atof_hex(&float64_info, &r, &err));
        return err;
    }

    uint64_t sign = (uint64_t)r.neg << 63;
    if (r.mantissa == 0) {
        *f = float64_frombits(sign);
        return NULL;
    }
    if (r.exp > 310) {  // overflow to ±Inf
        *f = float64_frombits(sign | (uint64_t)0x7FF << 52);
        return &strconv_err_range;
    }
    if (r.exp < -345) {  // underflow to ±0
        *f = float64_frombits(sign);
        return NULL;
    }
    // Exact rounding with single multiplication or division.
    if (!r.trunc && atof64_exact(r.mantissa, r.exp, r.neg, f)) return NULL;

    // Use fast unrounded scaling. The only possible error is
    // strconv_err_range, when the result overflows to ±Inf.
    uint64_t b = parse_float64(r.mantissa, (int)r.exp, sign, &err);
    *f = float64_frombits(b);
    if (!r.trunc) return err;
    // If additional digits were truncated from the mantissa but mantissa+1
    // converts to the same value, then the additional digits don't matter.
    so_error* err1 = NULL;
    if (b == parse_float64(r.mantissa + 1, (int)r.exp, sign, &err1)) return err;

    // Slow fallback.
    decimal dec;
    if (!decimal_set(&dec, so_string_slice(s, 0, *n))) {
        *f = 0;
        return &strconv_err_syntax;
    }
    bool ovf;
    *f = float64_frombits(decimal_float_bits(&dec, &float64_info, &ovf));
    return ovf ? &strconv_err_range : NULL;
}

// atof32 is like atof64 but for float32.
static so_error* atof32(so_string s, float* f, so_int* n) {
    *f = 0;
    double sf;
    if ((*n = special(s, &sf)) > 0) {
        *f = (float)sf;
        return NULL;
    }

    float_parts r;
    if ((*n = read_float(s, &r)) < 0) return &strconv_err_syntax;

    so_error* err = NULL;
    if (r.hex) {
        *f = float32_frombits((uint32_t)atof_hex(&float32_info, &r, &err));
        return err;
    }

    uint32_t sign = (uint32_t)r.neg << 31;
    if (r.mantissa == 0) {
        *f = float32_frombits(sign);
        return NULL;
    }
    if (r.exp > 40) {  // overflow to ±Inf
        *f = float32_frombits(sign | (uint32_t)0xFF << 23);
        return &strconv_err_range;
    }
    if (r.exp < -70) {  // underflow to ±0
        *f = float32_frombits(sign);
        return NULL;
    }
    if (!r.trunc && atof32_exact(r.mantissa, r.exp, r.neg, f)) return NULL;

    uint32_t b = parse_float32(r.mantissa, (int)r.exp, sign, &err);
    *f = float32_frombits(b);
    if (!r.trunc) return err;
    so_error* err1 = NULL;
    if (b == parse_float32(r.mantissa + 1, (int)r.exp, sign, &err1)) return err;

    // Slow fallback.
    decimal dec;
    if (!decimal_set(&dec, so_string_slice(s, 0, *n))) {
        *f = 0;
        return &strconv_err_syntax;
    }
    bool ovf;
    *f = float32_frombits((uint32_t)decimal_float_bits(&dec, &float32_info, &ovf));
    return ovf ? &strconv_err_range : NULL;
}

so_error* strconv_parse_float(so_string s, so_int bit_size, double* out) {
    double f;
    so_int n;
    so_error* err;
    if (bit_size == 32) {
        float f32;
        err = atof32(s, &f32, &n);
        f = f32;
    } else {
        err = atof64(s, &f, &n);
    }
    if (n != s.len) {
        f = 0;
        err = &strconv_err_syntax;
    }
    if (out != NULL) *out = f;
    return err;
}

// --- Formatting ---

static const char lowerhex[] = "0123456789abcdef";
static const char upperhex[] = "0123456789ABCDEF";

// set_digits writes the decimal digits of d (d >= 1) to buf, stores the
// decimal point position for d * 10^p in dp, and returns the number of
// digits, not counting trailing zeros.
static so_int set_digits(so_byte buf[24], uint64_t d, int p, so_int* dp) {
    so_bytes b = strconv_append_uint((so_bytes){buf, 0, 24}, d, 10);
    so_int nd = b.len;
    *dp = nd + p;
    while (nd > 0 && buf[nd - 1] == '0') nd--;
    return nd;
}

// fmt_efg formats the digits s[:nd] with decimal point dp in the 'e', 'E',
// 'f', 'g', or 'G' format.
static so_bytes fmt_efg(so_bytes dst, bool neg, const so_byte* s, so_int dp, so_int nd,
                        so_int prec, char fmt, bool shortest) {
    if (fmt == 'g' || fmt == 'G') {
        // Trailing fractional zeros in 'e' form will be trimmed.
        so_int eprec = prec;
        if (eprec > nd && nd >= dp) eprec = nd;
        // %e is used if the exponent from the conversion is less than -4 or
        // greater than or equal to the precision. If precision was the
        // shortest possible, use precision 6 for this decision.
        if (shortest) eprec = 6;
        so_int exp = dp - 1;
        if (exp < -4 || exp >= eprec) {
            if (prec > nd) prec = nd;
            prec--;
            fmt = fmt + 'e' - 'g';
        } else {
            if (prec > dp) prec = nd;
            prec = smax(prec - dp, 0);
            fmt = 'f';
        }
    }

    switch (fmt) {
        case 'e':
        case 'E': {  // %e: -d.ddddde±dd
            // Sign.
            if (neg) dst = so_append(dst, '-');

            // First digit.
            dst = so_append(dst, nd != 0 ? s[0] : '0');

            // .moredigits
            if (prec > 0) {
                dst = so_append(dst, '.');
                so_int i = 1;
                so_int m = smin(nd, prec + 1);
                if (i < m) {
                    dst = so_extend(dst, ((so_string){s + i, m - i}));
                    i = m;
                }
                for (; i <= prec; i++) dst = so_append(dst, '0');
            }

            // e±
            dst = so_append(dst, (so_byte)fmt);
            so_int exp = dp - 1;
            if (nd == 0) exp = 0;  // special case: 0 has exponent 0
            if (exp < 0) {
                dst = so_append(dst, '-');
                exp = -exp;
            } else {
                dst = so_append(dst, '+');
            }

            // dd or ddd
            if (exp < 10) {
                dst = so_append(dst, '0', (so_byte)(exp + '0'));
            } else if (exp < 100) {
                dst = so_append(dst, (so_byte)(exp / 10 + '0'), (so_byte)(exp % 10 + '0'));
            } else {
                dst = so_append(dst, (so_byte)(exp / 100 + '0'), (so_byte)(exp / 10 % 10 + '0'),
                                (so_byte)(exp % 10 + '0'));
            }
            return dst;
        }

        case 'f': {  // %f: -ddddddd.ddddd
            // Sign.
            if (neg) dst = so_append(dst, '-');

            // Integer, padded with zeros as needed.
            if (dp > 0) {
                so_int m = smin(nd, dp);
                dst = so_extend(dst, ((so_string){s, m}));
                for (; m < dp; m++) dst = so_append(dst, '0');
            } else {
                dst = so_append(dst, '0');
            }

            // Fraction.
            if (prec > 0) {
                dst = so_append(dst, '.');
                so_int lz = smin(prec, smax(0, -dp));  // leading zeros
                so_int off = dp + lz;
                so_int m = smin(prec - lz, smax(0, nd - off));  // middle digits
                so_int tz = smax(0, prec - lz - m);             // trailing zeros
                for (so_int i = 0; i < lz; i++) dst = so_append(dst, '0');
                if (m > 0) dst = so_extend(dst, ((so_string){s + off, m}));
                for (so_int i = 0; i < tz; i++) dst = so_append(dst, '0');
            }
            return dst;
        }
    }

    // Unknown format.
    return so_append(dst, '%', (so_byte)fmt);
}

// fmt_b formats mant * 2^exp as %b: -ddddddddp±ddd.
static so_bytes fmt_b(so_bytes dst, bool neg, uint64_t mant, so_int exp) {
    if (neg) dst = so_append(dst, '-');
    dst = strconv_append_uint(dst, mant, 10);
    dst = so_append(dst, 'p');
    if (exp >= 0) dst = so_append(dst, '+');
    return strconv_append_int(dst, exp, 10);
}

// fmt_x formats mant * 2^(exp-mantbits) as %x: -0x1.yyyyyyyyp±ddd or
// -0x0p+0 (y is hex digit, d is decimal digit).
static so_bytes fmt_x(so_bytes dst, so_int prec, char fmt, bool neg, uint64_t mant, so_int exp,
                      int mantbits) {
    if (mant == 0) exp = 0;

    // Shift digits so leading 1 (if any) is at bit 1<<60.
    mant <<= 60 - mantbits;
    while (mant != 0 && (mant & ((uint64_t)1 << 60)) == 0) {
        mant <<= 1;
        exp--;
    }

    // Round if requested.
    if (prec >= 0 && prec < 15) {
        int shift = (int)prec * 4;
        uint64_t extra = (mant << shift) & (((uint64_t)1 << 60) - 1);
        mant >>= 60 - shift;
        if ((extra | (mant & 1)) > (uint64_t)1 << 59) mant++;
        mant <<= 60 - shift;
        if ((mant & ((uint64_t)1 << 61)) != 0) {
            // Wrapped around.
            mant >>= 1;
            exp++;
        }
    }

    const char* hex = fmt == 'X' ? upperhex : lowerhex;

    // Sign, 0x, leading digit.
    if (neg) dst = so_append(dst, '-');
    dst = so_append(dst, '0', (so_byte)fmt, (so_byte)('0' + ((mant >> 60) & 1)));

    // .fraction
    mant <<= 4;  // remove leading 0 or 1
    if (prec < 0 && mant != 0) {
        dst = so_append(dst, '.');
        for (; mant != 0; mant <<= 4) dst = so_append(dst, (so_byte)hex[(mant >> 60) & 15]);
    } else if (prec > 0) {
        dst = so_append(dst, '.');
        for (so_int i = 0; i < prec; i++, mant <<= 4) {
            dst = so_append(dst, (so_byte)hex[(mant >> 60) & 15]);
        }
    }

    // p±
    dst = so_append(dst, fmt == 'X' ? 'P' : 'p');
    if (exp < 0) {
        dst = so_append(dst, '-');
        exp = -exp;
    } else {
        dst = so_append(dst, '+');
    }

    // dd or ddd or dddd
    if (exp < 100) {
        dst = so_append(dst, (so_byte)(exp / 10 + '0'), (so_byte)(exp % 10 + '0'));
    } else if (exp < 1000) {
        dst = so_append(dst, (so_byte)(exp / 100 + '0'), (so_byte)(exp / 10 % 10 + '0'),
                        (so_byte)(exp % 10 + '0'));
    } else {
        dst = so_append(dst, (so_byte)(exp / 1000 + '0'), (so_byte)(exp / 100 % 10 + '0'),
                        (so_byte)(exp / 10 % 10 + '0'), (so_byte)(exp % 10 + '0'));
    }
    return dst;
}

// ftoa formats the float with the given bits and layout.
static so_bytes ftoa(so_bytes dst, uint64_t bits, const float_info* flt, char fmt, so_int prec) {
    bool neg = bits >> (flt->expbits + flt->mantbits) != 0;
    int exp = (int)(bits >> flt->mantbits) & ((1 << flt->expbits) - 1);
    uint64_t mant = bits & (((uint64_t)1 << flt->mantbits) - 1);

    if (exp == (1 << flt->expbits) - 1) {
        // Inf, NaN.
        if (mant != 0) return so_extend(dst, so_str("NaN"));
        return so_extend(dst, neg ? so_str("-Inf") : so_str("+Inf"));
    }
    if (exp == 0) {
        exp++;  // denormalized
    } else {
        mant |= (uint64_t)1 << flt->mantbits;  // add implicit top bit
    }
    exp += flt->bias;

    // Pick off easy binary, hex formats.
    if (fmt == 'b') return fmt_b(dst, neg, mant, exp - flt->mantbits);
    if (fmt == 'x' || fmt == 'X') return fmt_x(dst, prec, fmt, neg, mant, exp, flt->mantbits);

    // Pick off zero.
    if (mant == 0) return fmt_efg(dst, neg, NULL, 0, 0, prec, fmt, prec < 0);

    so_byte buf[24];
    so_int dp = 0, nd = 0;
    int s = 64 - (int)bits_len64(mant);
    uint64_t m = mant << s;
    int e = exp - s - flt->mantbits;

    // Negative precision means "only as much as needed to be exact."
    if (prec < 0) {
        // Use fast unrounded scaling.
        int p;
        uint64_t d = short_float(flt, m, e, &p);
        nd = set_digits(buf, d, p, &dp);
        // Precision for shortest representation mode.
        switch (fmt) {
            case 'e':
            case 'E':
                prec = smax(nd - 1, 0);
                break;
            case 'f':
                prec = smax(nd - dp, 0);
                break;
            case 'g':
            case 'G':
                prec = nd;
                break;
        }
        return fmt_efg(dst, neg, buf, dp, nd, prec, fmt, true);
    }

    // Fixed number of digits.
    so_int digits = prec;
    switch (fmt) {
        case 'f':
            // %f precision specifies digits after the decimal point.
            // Estimate an upper bound on the total number of digits needed.
            // fixed_width_float will shorten as needed according to prec.
            if (exp >= 0) {
                digits = 1 + log10_pow2(1 + exp) + prec;
            } else {
                digits = 1 + prec - log10_pow2(-exp);
            }
            break;
        case 'e':
        case 'E':
            digits++;
            break;
        case 'g':
        case 'G':
            if (prec == 0) prec = 1;
            digits = prec;
            break;
        default:
            // Invalid mode.
            digits = 1;
    }
    if (digits <= 18) {
        // digits <= 0 happens for %f on very small numbers
        // and means that we're guaranteed to print all zeros.
        if (digits > 0) {
            int p;
            uint64_t d = fixed_width_float(m, e, (int)digits, prec, fmt, &p);
            if (d != 0) nd = set_digits(buf, d, p, &dp);
        }
        return fmt_efg(dst, neg, buf, dp, nd, prec, fmt, false);
    }

    // Slow bignum case. Only for non-shortest results.
    decimal d;
    d.neg = false;
    d.trunc = false;
    decimal_assign(&d, mant);
    decimal_shift(&d, exp - flt->mantbits);
    switch (fmt) {
        case 'e':
        case 'E':
            decimal_round(&d, prec + 1);
            break;
        case 'f':
            decimal_round(&d, d.dp + prec);
            break;
        case 'g':
        case 'G':
            if (prec == 0) prec = 1;
            decimal_round(&d, prec);
            break;
    }
    return fmt_efg(dst, neg, d.d, d.dp, d.nd, prec, fmt, false);
}

so_bytes strconv_append_float(so_bytes dst, double f, char fmt, so_int prec, so_int bit_size) {
    if (bit_size == 32) return ftoa(dst, float32_bits((float)f), &float32_info, fmt, prec);
    if (bit_size == 64) return ftoa(dst, float64_bits(f), &float64_info, fmt, prec);
    so_panic("strconv: illegal append_float/format_float bit_size");
}

so_string strconv_format_float(so_bytes dst, double f, char fmt, so_int prec, so_int bit_size) {
    return so_string_from_bytes(strconv_append_float(so_slice(dst, 0, 0), f, fmt, prec, bit_size));
}
