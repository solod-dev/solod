#include "so/testing/testing.h"
#include "so/unicode/unicode.h"

// Test vectors come from Go's unicode (see gen/unicode). They cover every
// Latin-1 rune, the runes around every table boundary, and runes outside
// the Unicode range.

typedef struct {
    so_rune r;
    bool letter, upper, lower, title, digit, space, control;
    so_rune to_upper, to_lower, to_title, simple_fold;
} rune_case;
static const rune_case rune_cases[] = {
#include "so/unicode/testdata/runes.inc"
};

static void test_is(testing_t* t) {
    for (so_int i = 0; i < so_countof(rune_cases); i++) {
        testing_row(t, i);
        const rune_case* c = &rune_cases[i];
        testing_want_equal(t, unicode_is_letter(c->r), c->letter);
        testing_want_equal(t, unicode_is_upper(c->r), c->upper);
        testing_want_equal(t, unicode_is_lower(c->r), c->lower);
        testing_want_equal(t, unicode_is_title(c->r), c->title);
        testing_want_equal(t, unicode_is_digit(c->r), c->digit);
        testing_want_equal(t, unicode_is_space(c->r), c->space);
        testing_want_equal(t, unicode_is_control(c->r), c->control);
    }
}

static void test_to(testing_t* t) {
    for (so_int i = 0; i < so_countof(rune_cases); i++) {
        testing_row(t, i);
        const rune_case* c = &rune_cases[i];
        testing_want_equal(t, unicode_to_upper(c->r), c->to_upper);
        testing_want_equal(t, unicode_to_lower(c->r), c->to_lower);
        testing_want_equal(t, unicode_to_title(c->r), c->to_title);
    }
}

static void test_simple_fold(testing_t* t) {
    for (so_int i = 0; i < so_countof(rune_cases); i++) {
        testing_row(t, i);
        const rune_case* c = &rune_cases[i];
        testing_want_equal(t, unicode_simple_fold(c->r), c->simple_fold);
    }
}

static void test_examples(testing_t* t) {
    testing_want_true(t, unicode_is_letter(0x1D400));            // 𝐀, a 32-bit range
    testing_want_true(t, unicode_is_title(0x01C5));              // ǅ
    testing_want_true(t, unicode_is_digit(0x0663));              // ٣
    testing_want_true(t, unicode_is_space(0x2003));              // em space
    testing_want_equal(t, unicode_to_upper(0x00DF), 0x00DF);     // ß has no simple upper case
    testing_want_equal(t, unicode_to_title(0x01C6), 0x01C5);     // ǆ -> ǅ
    testing_want_equal(t, unicode_to_lower(0x0130), 0x0069);     // İ -> i
    testing_want_equal(t, unicode_to_upper(0x0101), 0x0100);     // ā -> Ā, an upper-lower sequence
    testing_want_equal(t, unicode_simple_fold('k'), 0x212A);     // k -> Kelvin sign
    testing_want_equal(t, unicode_simple_fold(0x212A), 'K');     // and back to K
    testing_want_equal(t, unicode_simple_fold(0x0130), 0x0130);  // İ folds to itself
    testing_want_true(t, unicode_version.len > 0);
}

static const testing_test tests[] = {
    {"is", test_is},
    {"to", test_to},
    {"simple_fold", test_simple_fold},
    {"examples", test_examples},
};

const testing_suite unicode_tests = {"unicode", tests, so_countof(tests)};
