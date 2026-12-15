#include "so/testing/testing.h"
#include "so/unicode/unicode.h"

static void example_classes(testing_t* t) {
    // Classify runes. Works beyond ASCII.
    testing_want_true(t, unicode_is_letter('a'));
    testing_want_true(t, unicode_is_letter(0x00E9));  // é
    testing_want_true(t, !unicode_is_letter('1'));

    testing_want_true(t, unicode_is_digit('7'));
    testing_want_true(t, unicode_is_digit(0x0663));  // Arabic-Indic digit three

    testing_want_true(t, unicode_is_space(' '));
    testing_want_true(t, unicode_is_space(0x00A0));  // no-break space

    testing_want_true(t, unicode_is_upper('Q'));
    testing_want_true(t, unicode_is_lower(0x03B1));  // α
}

static void example_case(testing_t* t) {
    // Convert runes between cases.
    testing_want_equal(t, unicode_to_upper('a'), 'A');
    testing_want_equal(t, unicode_to_upper(0x00E9), 0x00C9);  // é -> É
    testing_want_equal(t, unicode_to_lower(0x03A3), 0x03C3);  // Σ -> σ

    // Runes without a case map to themselves.
    testing_want_equal(t, unicode_to_upper('1'), '1');

    // simple_fold iterates over runes that are equal under case folding.
    testing_want_equal(t, unicode_simple_fold('A'), 'a');
    testing_want_equal(t, unicode_simple_fold('a'), 'A');
}

static const testing_test tests[] = {
    {"classes", example_classes},
    {"case", example_case},
};

const testing_suite unicode_examples = {"unicode_examples", tests, so_countof(tests)};
