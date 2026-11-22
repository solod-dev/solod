// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/unicode/unicode.h"

// range16 is a range of 16-bit code points from lo to hi inclusive, with
// the given stride.
typedef struct {
    uint16_t lo, hi, stride;
} range16;

// range32 is like range16 for code points that don't fit in 16 bits.
// lo and hi are always >= 1<<16.
typedef struct {
    uint32_t lo, hi, stride;
} range32;

// range_table is a set of code points as sorted, non-overlapping ranges.
// latin_offset is the number of entries in r16 with hi <= unicode_max_latin1.
typedef struct {
    const range16* r16;
    so_int n16;
    const range32* r32;
    so_int n32;
    so_int latin_offset;
} range_table;

// Indices into the delta array of case_range.
enum { upper_case,
       lower_case,
       title_case,
       max_case };

// case_range maps the code points from lo to hi inclusive to the other
// cases by adding delta. A delta of upper_lower marks a sequence of
// alternating upper and lower case pairs.
typedef struct {
    uint32_t lo, hi;
    int32_t delta[max_case];
} case_range;

#define upper_lower (unicode_max_rune + 1)

// fold_pair is an entry of case_orbit: simple folding maps from to to.
typedef struct {
    uint16_t from, to;
} fold_pair;

// Bit masks for each code point under U+0100, for fast lookup.
enum {
    p_c = 1 << 0,        // a control character
    p_lu = 1 << 1,       // an upper case letter
    p_ll = 1 << 2,       // a lower case letter
    p_lo = p_lu | p_ll,  // a letter that is neither upper nor lower case
    p_lmask = p_lo,
};

#include "so/unicode/tables.inc"

// linear_max is the maximum size table for linear search for non-Latin-1
// runes. Go derives it by running 'go test -calibrate'.
#define linear_max 18

// is16 reports whether r is in the sorted array of 16-bit ranges.
static bool is16(const range16* ranges, so_int n, uint16_t r) {
    if (n <= linear_max || r <= unicode_max_latin1) {
        for (so_int i = 0; i < n; i++) {
            const range16* rg = &ranges[i];
            if (r < rg->lo) return false;
            if (r <= rg->hi) return rg->stride == 1 || (r - rg->lo) % rg->stride == 0;
        }
        return false;
    }
    so_int lo = 0, hi = n;
    while (lo < hi) {
        so_int m = lo + (hi - lo) / 2;
        const range16* rg = &ranges[m];
        if (rg->lo <= r && r <= rg->hi) return rg->stride == 1 || (r - rg->lo) % rg->stride == 0;
        if (r < rg->lo) {
            hi = m;
        } else {
            lo = m + 1;
        }
    }
    return false;
}

// is32 reports whether r is in the sorted array of 32-bit ranges.
static bool is32(const range32* ranges, so_int n, uint32_t r) {
    if (n <= linear_max) {
        for (so_int i = 0; i < n; i++) {
            const range32* rg = &ranges[i];
            if (r < rg->lo) return false;
            if (r <= rg->hi) return rg->stride == 1 || (r - rg->lo) % rg->stride == 0;
        }
        return false;
    }
    so_int lo = 0, hi = n;
    while (lo < hi) {
        so_int m = lo + (hi - lo) / 2;
        const range32* rg = &ranges[m];
        if (rg->lo <= r && r <= rg->hi) return rg->stride == 1 || (r - rg->lo) % rg->stride == 0;
        if (r < rg->lo) {
            hi = m;
        } else {
            lo = m + 1;
        }
    }
    return false;
}

// is_excluding_latin reports whether r is in the table, skipping the
// Latin-1 ranges that the callers have already handled.
static bool is_excluding_latin(const range_table* t, so_rune r) {
    // Compare as uint32 to correctly handle negative runes.
    so_int off = t->latin_offset;
    if (t->n16 > off && (uint32_t)r <= t->r16[t->n16 - 1].hi) {
        return is16(t->r16 + off, t->n16 - off, (uint16_t)r);
    }
    if (t->n32 > 0 && r >= (so_rune)t->r32[0].lo) {
        return is32(t->r32, t->n32, (uint32_t)r);
    }
    return false;
}

bool unicode_is_letter(so_rune r) {
    if ((uint32_t)r <= unicode_max_latin1) return (properties[r] & p_lmask) != 0;
    return is_excluding_latin(&letter, r);
}

bool unicode_is_upper(so_rune r) {
    if ((uint32_t)r <= unicode_max_latin1) return (properties[r] & p_lmask) == p_lu;
    return is_excluding_latin(&upper, r);
}

bool unicode_is_lower(so_rune r) {
    if ((uint32_t)r <= unicode_max_latin1) return (properties[r] & p_lmask) == p_ll;
    return is_excluding_latin(&lower, r);
}

bool unicode_is_title(so_rune r) {
    if (r <= unicode_max_latin1) return false;
    return is_excluding_latin(&title, r);
}

bool unicode_is_digit(so_rune r) {
    if (r <= unicode_max_latin1) return '0' <= r && r <= '9';
    return is_excluding_latin(&digit, r);
}

bool unicode_is_space(so_rune r) {
    // This property isn't the same as Z; special-case it.
    if (r <= unicode_max_latin1) {
        switch (r) {
            case '\t':
            case '\n':
            case '\v':
            case '\f':
            case '\r':
            case ' ':
            case 0x85:
            case 0xA0:
                return true;
        }
        return false;
    }
    return is_excluding_latin(&white_space, r);
}

bool unicode_is_control(so_rune r) {
    // All control characters are < unicode_max_latin1.
    return (uint32_t)r <= unicode_max_latin1 && (properties[r] & p_c) != 0;
}

// lookup_case_range returns the case_range mapping for rune r, or NULL if
// no mapping exists for r.
static const case_range* lookup_case_range(so_rune r) {
    // Binary search over the ranges.
    so_int lo = 0, hi = so_countof(case_ranges);
    while (lo < hi) {
        so_int m = lo + (hi - lo) / 2;
        const case_range* cr = &case_ranges[m];
        if ((so_rune)cr->lo <= r && r <= (so_rune)cr->hi) return cr;
        if (r < (so_rune)cr->lo) {
            hi = m;
        } else {
            lo = m + 1;
        }
    }
    return NULL;
}

// convert_case converts r to case c using case_range cr.
static so_rune convert_case(int c, so_rune r, const case_range* cr) {
    int32_t delta = cr->delta[c];
    if (delta > unicode_max_rune) {
        // In an upper-lower sequence, which always starts with an upper
        // case letter, the real deltas always look like:
        //   {0, 1, 0}    upper_case (lower is next)
        //   {-1, 0, -1}  lower_case (upper, title are previous)
        // The characters at even offsets from the beginning of the sequence
        // are upper case; the ones at odd offsets are lower. The correct
        // mapping can be done by clearing or setting the low bit in the
        // sequence offset. The constants upper_case and title_case are even
        // while lower_case is odd, so we take the low bit from c.
        so_rune lo = (so_rune)cr->lo;
        return lo + (((r - lo) & ~1) | (c & 1));
    }
    return r + delta;
}

// to maps the rune to case c using case_ranges.
static so_rune to(int c, so_rune r) {
    const case_range* cr = lookup_case_range(r);
    return cr != NULL ? convert_case(c, r, cr) : r;
}

so_rune unicode_to_upper(so_rune r) {
    if (r <= unicode_max_ascii) return ('a' <= r && r <= 'z') ? r - ('a' - 'A') : r;
    return to(upper_case, r);
}

so_rune unicode_to_lower(so_rune r) {
    if (r <= unicode_max_ascii) return ('A' <= r && r <= 'Z') ? r + ('a' - 'A') : r;
    return to(lower_case, r);
}

so_rune unicode_to_title(so_rune r) {
    // Title case is upper case for ASCII.
    if (r <= unicode_max_ascii) return ('a' <= r && r <= 'z') ? r - ('a' - 'A') : r;
    return to(title_case, r);
}

so_rune unicode_simple_fold(so_rune r) {
    if (r < 0 || r > unicode_max_rune) return r;
    if (r <= unicode_max_ascii) return ascii_fold[r];

    // Consult case_orbit for special cases.
    so_int lo = 0, hi = so_countof(case_orbit);
    while (lo < hi) {
        so_int m = lo + (hi - lo) / 2;
        if ((so_rune)case_orbit[m].from < r) {
            lo = m + 1;
        } else {
            hi = m;
        }
    }
    if (lo < so_countof(case_orbit) && (so_rune)case_orbit[lo].from == r) return case_orbit[lo].to;

    // No folding specified. This is a one- or two-element equivalence
    // class containing rune and to_lower(rune) and to_upper(rune) if they
    // are different from rune.
    const case_range* cr = lookup_case_range(r);
    if (cr != NULL) {
        so_rune l = convert_case(lower_case, r, cr);
        if (l != r) return l;
        return convert_case(upper_case, r, cr);
    }
    return r;
}
