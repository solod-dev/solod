// Command strings generates test vectors for so/strings by running Go's
// strings over a corpus of inputs. The corpus is based on the tables in
// Go's strings_test.go (Copyright 2009 The Go Authors, BSD license).
//
// Usage: go run ./strings <outdir>
package main

import (
	"fmt"
	"os"
	"path/filepath"
	"slices"
	"strings"
	"unicode"
	"unicode/utf8"
)

// pairs are {s, sep} inputs for index, last_index and count.
var pairs = [][2]string{
	// indexTests
	{"", ""}, {"", "a"}, {"", "foo"}, {"fo", "foo"}, {"foo", "foo"}, {"oofofoofooo", "f"},
	{"oofofoofooo", "foo"}, {"barfoobarfoo", "foo"}, {"foo", ""}, {"foo", "o"}, {"abcABCabc", "A"},
	{"jrzm6jjhorimglljrea4w3rlgosts0w2gia17hno2td4qd1jz", "jz"},
	{"ekkuk5oft4eq0ocpacknhwouic1uua46unx12l37nioq9wbpnocqks6", "ks6"},
	{"999f2xmimunbuyew5vrkla9cpwhmxan8o98ec", "98ec"},
	{"9lpt9r98i04k8bz6c6dsrthb96bhi", "96bhi"},
	{"55u558eqfaod2r2gu42xxsu631xf0zobs5840vl", "5840vl"},
	{"x", "a"}, {"x", "x"}, {"abc", "a"}, {"abc", "b"}, {"abc", "c"}, {"abc", "x"},
	{"barfoobarfooyyyzzzyyyzzzyyyzzzyyyxxxzzzyyy", "x"},
	{"fofofofooofoboo", "oo"}, {"fofofofofofoboo", "ob"}, {"fofofofofofoboo", "boo"},
	{"fofofofofofoboo", "oboo"}, {"fofofofofoooboo", "fooo"},
	{"fofofofofofoboo", "foboo"}, {"fofofofofofoboo", "fofob"},
	{"fofofofofofofoffofoobarfoo", "foffof"}, {"fofofofofoofofoffofoobarfoo", "foffof"},
	{"fofofofofofoffofoffofoobarfoo", "foffofo"}, {"fofofofofoofofoffofoobarfoo", "foffofo"},
	{"fofofofofoofofoffofoobarfoo", "foffofoo"}, {"fofofofofofoffofoffofoobarfoo", "foffofoo"},
	{"fofofofofoofofoffofoobarfoo", "foffofoob"}, {"fofofofofofoffofoffofoobarfoo", "foffofoob"},
	{"fofofofofoofofoffofoobarfoo", "foffofooba"}, {"fofofofofofoffofoffofoobarfoo", "foffofooba"},
	{"fofofofofoofofoffofoobarfoo", "foffofoobar"},
	{"fofofofofofoffofoffofoobarfoo", "foffofoobarf"},
	{"oxoxoxoxoxoxoxoxoxoxoxoy", "oy"}, {"oxoxoxoxoxoxoxoxoxoxoxox", "oy"},
	{"oxoxoxoxoxoxoxoxoxoxox", "oxoy"}, {"oxoxoxoxoxoxoxoxoxoxoxoy", "oxoy"},
	{"xx0123456789012345678901234567890123456789012345678901234567890120123456789012345678901234567890123456xxx", "0123456789012345678901234567890123456789012345678901234567890120123456789012345678901234567890123456"},
	{"oxoxoxoxoxoxoxoxoxoxoxoyoxoxoxoxoxoxoxoxoxoxoxox", "oxoxoxoxoxoxoxoxoxoxoxoxoxox"},
	// lastIndexTests
	{"", "a"}, {"fo", "foo"}, {"oofofoofooo", "of"}, {"oofofoofooo", "o"}, {"abcABCabc", "a"},
	// countTests
	{"", "notempty"}, {"notempty", ""}, {"smaller", "not smaller"}, {"12345678987654321", "6"},
	{"611161116", "6"}, {"notequal", "NotEqual"}, {"equal", "equal"}, {"abc1231231123q", "123"},
	{"11111", "11"}, {"☺☻☹", ""}, {"☺☻☹", "☻"}, {"a\x80b", ""},
	// Non-ASCII and binary bytes.
	{"日a本b語ç日ð本Ê語þ日¥本¼語i日©", "日"}, {"日a本b語ç日ð本Ê語þ日¥本¼語i日©", "語i"},
	{"\x00\xff\x00\xff\x00", "\xff\x00"}, {"\xff\xff\xff", "\xff\xff"},
}

// rabinKarp returns inputs that make index give up on the byte search and
// switch to Rabin-Karp: long runs that match the first two bytes of sep.
func rabinKarp() [][2]string {
	var out [][2]string
	for _, n := range []int{16, 64, 200} {
		run := strings.Repeat("a", n)
		out = append(out,
			[2]string{run + "b", "aab"},
			[2]string{run + "b" + run, "aaab"},
			[2]string{run, "aab"},
			[2]string{run + "b", "ab"},
			[2]string{run + "ba", "aba"},
			[2]string{strings.Repeat("ab", n) + "c", "abc"},
			[2]string{strings.Repeat("ab", n) + "c", "ababc"},
			[2]string{strings.Repeat("ab", n), "abac"},
			[2]string{"c" + strings.Repeat("ab", n), "cab"},
		)
	}
	return out
}

// compares are {a, b} inputs for compare (compareTests plus lengths).
var compares = [][2]string{
	{"", ""}, {"a", ""}, {"", "a"}, {"abc", "abc"}, {"ab", "abc"}, {"abc", "ab"},
	{"x", "ab"}, {"ab", "x"}, {"x", "a"}, {"b", "x"}, {"abcdefgh", "abcdefgh"},
	{"abcdefghi", "abcdefghi"}, {"abcdefghi", "abcdefghj"}, {"abcdefghj", "abcdefghi"},
	{"\x00", ""}, {"\x00", "\x00"}, {"\xff", "\x00"}, {"\x00", "\xff"}, {"\x80", "\x7f"},
	{"日本", "日本語"}, {"日本語", "日本"}, {"a\x00b", "a\x00c"},
}

// dots is a long ASCII string from Go's tests.
const dots = "1....2....3....4"

// space has every kind of white space from Go's tests.
const space = "\t\v\r\f\n\u0085\u00a0\u2000\u3000"

// runeTests are {s, r} inputs for index_rune (Go's TestIndexRune).
var runeTests = []struct {
	s string
	r rune
}{
	{"", 'a'}, {"", '☺'}, {"foo", '☹'}, {"foo", 'o'}, {"foo☺bar", '☺'}, {"foo☺☻☹bar", '☹'},
	{"a A x", 'A'}, {"some_text=some_value", '='}, {"☺a", 'a'}, {"a☻☺b", '☺'},
	// RuneError matches any invalid UTF-8 byte sequence.
	{"�", '�'}, {"\xff", '�'}, {"☻x�", '�'}, {"☻x\xe2\x98", '�'}, {"☻x\xe2\x98�", '�'},
	{"☻x\xe2\x98x", '�'},
	// Invalid rune values never match.
	{"a☺b☻c☹d\xe2\x98�\xff�\xed\xa0\x80", -1},
	{"a☺b☻c☹d\xe2\x98�\xff�\xed\xa0\x80", 0xD800},
	{"a☺b☻c☹d\xe2\x98�\xff�\xed\xa0\x80", utf8.MaxRune + 1},
	// 2 bytes
	{"ӆ", 'ӆ'}, {"a", 'ӆ'}, {"  ӆ", 'ӆ'}, {"  a", 'ӆ'},
	{strings.Repeat("ц", 64) + "ӆ", 'ӆ'}, {strings.Repeat("Ꙁ", 64) + "Ꚁ", '䚀'},
	// 3 bytes
	{"Ꚁ", 'Ꚁ'}, {"a", 'Ꚁ'}, {"  Ꚁ", 'Ꚁ'}, {"  a", 'Ꚁ'},
	{strings.Repeat("Ꙁ", 64) + "Ꚁ", 'Ꚁ'}, {strings.Repeat("𡋀", 64) + "𡌀", '𣌀'},
	// 4 bytes
	{"𡌀", '𡌀'}, {"a", '𡌀'}, {"  𡌀", '𡌀'}, {"  a", '𡌀'},
	{strings.Repeat("𡋀", 64) + "𡌀", '𡌀'}, {strings.Repeat("𡋀", 64), '𡌀'},
	// Cutover in the middle of a rune with runs of equal bytes.
	{"aaaaaKKKK\U000bc104", '\U000bc104'}, {"aaaaaKKKK鄄", '鄄'},
	{"aaKKKKKa\U000bc104", '\U000bc104'}, {"aaKKKKKa鄄", '鄄'},
	// Matches that need the slow loop after the cutover.
	{strings.Repeat("ц", 200) + "ӆ", 'ӆ'}, {strings.Repeat("ц", 200), 'ӆ'},
	{strings.Repeat("\xd1", 100) + "ӆ" + strings.Repeat("\x86", 100), 'ӆ'},
	{strings.Repeat("Ꙁ", 100) + "Ꚁ", '䚀'}, {strings.Repeat("Ꙁ", 100) + "Ꚁ" + "䚀", '䚀'},
}

// anyTests are {s, chars} inputs for index_any and last_index_any (Go's
// indexAnyTests and lastIndexAnyTests, plus long strings for the ASCII set).
var anyTests = [][2]string{
	{"", ""}, {"", "a"}, {"", "abc"}, {"a", ""}, {"a", "a"}, {"\x80", "\xffb"}, {"aaa", "a"},
	{"abc", "xyz"}, {"abc", "xcz"}, {"abc", "ab"}, {"ab☺c", "x☺yz"}, {"a☺b☻c☹d", "cx"},
	{"a☺b☻c☹d", "uvw☻xyz"}, {"aRegExp*", ".(|)*+?^$[]"}, {"a.RegExp*", ".(|)*+?^$[]"},
	{dots + dots + dots, " "}, {"012abcba210", "\xffb"}, {"012\x80bcb\x80210", "\xffb"},
	{"0123456\xcf\x80abc", "\xcfb\x80"},
	{"0123456789abcdef", "fa"}, {"0123456789abcdef", "xy"}, {"0123456789abcdef", "☺"},
	{"0123456789☺abcdef", "☺x"}, {"0123456789☺abcdef☺", "☺"}, {"0123456789\xffabc", "\xff"},
	{"0123456789\xffabc", "\x80"}, {"☺", "\xe2"}, {"☺", "☺"}, {"☺☻", "☻"}, {"\xe2\x98", "\xffa"},
}

// trimTests are {s, cutset} inputs for trim, trim_left and trim_right (Go's
// trimTests plus Unicode cutsets).
var trimTests = [][2]string{
	{"abba", "a"}, {"abba", "ab"}, {"abba", "b"}, {"<tag>", "<>"}, {"* listitem", " *"},
	{`"quote"`, `"`}, {"\u2C6F\u2C6F\u0250\u0250\u2C6F\u2C6F", "\u2C6F"},
	{"\x80test\xff", "\xff"}, {" Ġ ", " "}, {" Ġİ0", "0 "}, {"abba", ""}, {"", "123"},
	{"", ""}, {"☺\xc0", "☺"}, {"aaa", "a"}, {"aaa", "ab"}, {"☺☻a☺☻", "☺☻"}, {"☺☻a☺☻", "☻"},
	{"\xc0a\xc0", "\xc0"}, {"\xc0a\xc0", "�"}, {"日本語日本", "日本"}, {"x日本語本日x", "日本x"},
}

// prefixTests are {s, affix} inputs for the prefix and suffix functions
// (Go's trimTests, cutPrefixTests and cutSuffixTests).
var prefixTests = [][2]string{
	{"aabb", "a"}, {"aabb", "b"}, {"abc", "a"}, {"abc", "bc"}, {"abc", "abc"}, {"abc", ""},
	{"abc", "d"}, {"", "d"}, {"", ""}, {"abc", "abcd"}, {"abc", "xabc"}, {"日本語", "日"},
	{"日本語", "語"}, {"日本語", "\xe6"}, {"日本語", "\x9e"},
}

// cutTests are {s, sep} inputs for cut (Go's cutTests).
var cutTests = [][2]string{
	{"abc", "b"}, {"abc", "a"}, {"abc", "c"}, {"abc", "abc"}, {"abc", ""}, {"abc", "d"},
	{"", "d"}, {"", ""}, {"a,b,c", ","}, {"日本語", "本"}, {"oxoxoxoxoxoxoxoxoxoxoxoy", "oxoy"},
}

// trimSpaceTests are inputs for trim_space (Go's trimSpaceTests).
var trimSpaceTests = []string{
	"", "abc", space + "abc" + space, " ", " \t\r\n \t\t\r\r\n\n ", " \t\r\n x\t\t\r\r\n\n ",
	" \u2000\t\r\n x\t\t\r\r\ny\n \u3000", "1 \t\r\n2", " x\x80", " x\xc0", "x \xc0\xc0 ",
	"x \xc0", "x \xc0 ", "x ☺\xc0\xc0 ", "x ☺ ", space, "\u3000x\u3000", "x\u0085",
}

// predicates are the named predicates of Go's trimFuncTests. The test file
// defines C functions with the same names.
var predicates = map[string]func(rune) bool{
	"is_space":       unicode.IsSpace,
	"is_digit":       unicode.IsDigit,
	"is_upper":       unicode.IsUpper,
	"not_space":      func(r rune) bool { return !unicode.IsSpace(r) },
	"not_digit":      func(r rune) bool { return !unicode.IsDigit(r) },
	"is_valid_rune":  func(r rune) bool { return r != utf8.RuneError },
	"not_valid_rune": func(r rune) bool { return r == utf8.RuneError },
}

// funcTests are {predicate, s} inputs for the _func functions (Go's
// trimFuncTests and indexFuncTests).
var funcTests = [][2]string{
	{"is_space", space + " hello " + space},
	{"is_digit", "\u0e50\u0e5212hello34\u0e50\u0e51"},
	{"is_upper", "\u2C6F\u2C6F\u2C6F\u2C6FABCDhelloEF\u2C6F\u2C6FGH\u2C6F\u2C6F"},
	{"not_space", "hello" + space + "hello"},
	{"not_digit", "hello\u0e50\u0e521234\u0e50\u0e51helo"},
	{"is_valid_rune", "ab\xc0a\xc0cd"}, {"not_valid_rune", "\xc0a\xc0"},
	{"is_space", ""}, {"is_space", " "}, {"is_valid_rune", "\x80"}, {"not_valid_rune", "\x80"},
	{"is_space", "abc"}, {"is_digit", "0123"}, {"is_upper", "abc"}, {"is_upper", "ABC"},
	{"is_valid_rune", "\xe2\x98"}, {"is_digit", "\xff1\xff"}, {"not_valid_rune", "a\xe2\x98"},
}

// foldTests are {s, t} inputs for equal_fold (Go's EqualFoldTests, plus
// invalid UTF-8 and runs that switch from ASCII to Unicode).
var foldTests = [][2]string{
	{"abc", "abc"}, {"ABcd", "ABcd"}, {"123abc", "123ABC"}, {"αβδ", "ΑΒΔ"}, {"abc", "xyz"},
	{"abc", "XYZ"}, {"abcdefghijk", "abcdefghijX"}, {"abcdefghijk", "abcdefghij\u212A"},
	{"abcdefghijK", "abcdefghij\u212A"}, {"abcdefghijkz", "abcdefghij\u212Ay"},
	{"abcdefghijKz", "abcdefghij\u212Ay"}, {"1", "2"}, {"utf-8", "US-ASCII"},
	{"", ""}, {"a", ""}, {"abc", "ab"}, {"Straße", "STRASSE"}, {"straße", "STRAẞE"},
	{"ΣΊΣΥΦΟΣ", "σίσυφος"}, {"ΣΊΣΥΦΟΣ", "ςίσυφοσ"}, {"İstanbul", "istanbul"},
	{"ıi", "II"}, {"a\xffb", "A\xffB"}, {"a\xffb", "A\xfeB"}, {"\xff", "\uFFFD"},
	{"é", "É"}, {"é", "e"}, {"é", "éa"}, {"éa", "é"}, {"@", "`"}, {"[", "{"},
}

// foldRunes are runes from simple folding's special cases. equal_fold is
// tested on every pair of them.
var foldRunes = []string{
	"A", "a", "K", "k", "\u212A", "S", "s", "ſ", "ß", "ẞ", "İ", "I", "i", "ı", "ρ", "ϱ", "Ρ",
	"Σ", "σ", "ς", "ͅ", "Ι", "ι", "ι", "\u13b0", "\uab80", "ǅ", "ǆ", "Ǆ", "\xff", "\uFFFD", "1",
}

// repeatTests are {s, count} inputs for repeat (Go's RepeatTests; the long
// results are tested in C).
var repeatTests = []struct {
	s     string
	count int
}{
	{"", 0}, {"", 1}, {"", 2}, {"-", 0}, {"-", 1}, {"-", 10}, {"abc ", 3}, {" ", 1}, {"--", 2},
	{"===", 2}, {"000", 3}, {"\t\t\t\t", 4}, {" ", 100}, {"☺", 5}, {"\x00", 3},
}

// replaceTests are {s, old, new, n} inputs for replace (Go's ReplaceTests,
// plus invalid UTF-8 and shrinking replacements).
var replaceTests = []struct {
	s, old, new string
	n           int
}{
	{"hello", "l", "L", 0}, {"hello", "l", "L", -1}, {"hello", "x", "X", -1}, {"", "x", "X", -1},
	{"radar", "r", "<r>", -1}, {"", "", "<>", -1}, {"banana", "a", "<>", -1},
	{"banana", "a", "<>", 1}, {"banana", "a", "<>", 1000}, {"banana", "an", "<>", -1},
	{"banana", "ana", "<>", -1}, {"banana", "", "<>", -1}, {"banana", "", "<>", 10},
	{"banana", "", "<>", 6}, {"banana", "", "<>", 5}, {"banana", "", "<>", 1},
	{"banana", "a", "a", -1}, {"banana", "a", "a", 1}, {"☺☻☹", "", "<>", -1},
	{"banana", "an", "", -1}, {"banana", "banana", "", -1}, {"aaaa", "aa", "b", -1},
	{"a\xffb\xe2\x98c", "", ".", -1}, {"☺☻☹", "☻", "x", -1}, {"☺☻☹", "", "", -1},
}

// joinTests are {elems, sep} inputs for join.
var joinTests = []struct {
	elems []string
	sep   string
}{
	{nil, ""}, {nil, ", "}, {[]string{""}, ", "}, {[]string{"a"}, ", "},
	{[]string{"a", "b", "c"}, ""}, {[]string{"a", "b", "c"}, ", "}, {[]string{"a", "b", "c"}, "☺"},
	{[]string{"", ""}, ", "}, {[]string{"", "", ""}, ""}, {[]string{"", "", ""}, "-"},
	{[]string{"日本", "語"}, "\xff"},
}

// splitTests are {s, sep} inputs for split_seq and split_after_seq (Go's
// splittests and splitaftertests, plus edge cases).
var splitTests = [][2]string{
	{"abcd", ""}, {"☺☻☹", ""}, {"a,b,c,d", ","}, {"1 2 3 4", " "}, {"1 2", " "},
	{"123", ""}, {"a,b,c", ","}, {"a,b", ","}, {"☺☻☹", "☹"}, {"☺☻☹", "~"},
	{"1 2 3 4", ""}, {"", ""}, {"", ","}, {",", ","}, {",,", ","}, {"a,,b", ","},
	{"a,b,", ","}, {",a,b", ","}, {"--ab--cd--", "--"}, {"a\xffb\xe2\x98c", ""},
	{"aaa", "aa"}, {"abc", "abc"}, {"abc", "abcd"},
}

// fieldsTests are inputs for fields_seq (Go's fieldstests).
var fieldsTests = []string{
	"", " ", " \t ", "\u2000", "  abc  ", "1 2 3 4", "1  2  3  4", "1\t\t2\t\t3\t4",
	"1\u20002\u20013\u20024", "\u2000\u2001\u2002", "\n™\t™\n", "\n\u20001™2\u2000 \u2001 ™",
	"\n1\uFFFD \uFFFD2\u20003\uFFFD4", "1\xa0\xa02\xa0\xa03\xa04", "\x85", "\x85abc",
	"a\xffb c", "\xc2\x85 x",
}

// linesTests are inputs for lines.
var linesTests = []string{
	"", "\n", "\n\n", "abc", "abc\n", "abc\ndef", "abc\ndef\n", "a\r\nb", "\nabc\n\n", "☺\n☻",
}

// runesTests are inputs for runes_seq, with invalid, truncated, overlong,
// surrogate and out-of-range UTF-8.
var runesTests = []string{
	"", "abc", "héllo", "Hello, 世界", "\U0010FFFF", "�", "\x00\x7f\x80", "\xff",
	"a\xffb", "\xe2\x98", "\xe2\x98b", "\xed\xa0\x80", "\xc0\x80", "\xf4\x90\x80\x80",
	"\xc2\x85☺\xf0\x9f\x98", "\xf0\x9f\x98\x80x",
}

// caseTests are inputs for to_upper, to_lower and to_title (Go's
// upperTests and lowerTests, plus special cases and invalid UTF-8).
var caseTests = []string{
	"", "ONLYUPPER", "abc", "AbC123", "azAZ09_", "@[`{", "longStrinGwitHmixofsmaLLandcAps",
	"RENAN BASTOS 93 AOSDAJDJAIDJAIDAJIaidsjjaidijadsjiadjiOOKKO",
	"long\u0250string\u0250with\u0250nonascii\u2C6Fchars",
	"LONG\u2C6FSTRING\u2C6FWITH\u2C6FNONASCII\u2C6FCHARS",
	"\u0250\u0250\u0250\u0250\u0250", "\u2C6D\u2C6D\u2C6D\u2C6D\u2C6D",
	"a\u0080\U0010FFFF", "A\u0080\U0010FFFF", "Straße ẞ", "İstanbul ıi", "ǅǆǄ dž",
	"ſ K \u212A", "ΣΊΣΥΦΟΣ σίσυφος", "Hello, 世界", "\xff", "a\xffb", "\xe2\x98", "abc\x80",
	"\uFFFD", "\x00\x7f",
}

// mappings are the named mappings of Go's TestMap, plus a few more. The
// test file defines C functions with the same names.
var mappings = map[string]func(rune) rune{
	"identity": func(r rune) rune { return r },
	"rot13": func(r rune) rune {
		if r >= 'a' && r <= 'z' {
			return (r-'a'+13)%26 + 'a'
		}
		if r >= 'A' && r <= 'Z' {
			return (r-'A'+13)%26 + 'A'
		}
		return r
	},
	"max_rune": func(rune) rune { return unicode.MaxRune },
	"min_rune": func(rune) rune { return 'a' },
	"drop_space": func(r rune) rune {
		if unicode.IsSpace(r) {
			return -1
		}
		return r
	},
	"drop_non_ascii": func(r rune) rune {
		if r >= utf8.RuneSelf {
			return -1
		}
		return r
	},
	"swap_ends": func(r rune) rune {
		switch r {
		case utf8.RuneSelf:
			return unicode.MaxRune
		case unicode.MaxRune:
			return utf8.RuneSelf
		}
		return r
	},
	"to_invalid": func(r rune) rune {
		if r == 'x' {
			return 0xD800 // a surrogate half encodes as utf8.RuneError
		}
		if r == 'y' {
			return unicode.MaxRune + 1
		}
		return r
	},
}

// mapTests are {mapping, s} inputs for map.
var mapTests = [][2]string{
	{"identity", ""}, {"identity", "Input string"}, {"identity", "Hello\255World"},
	{"identity", "a\xe2\x98b\uFFFD"}, {"rot13", "a to zed"}, {"rot13", "n gb mrq"},
	{"max_rune", "aaaaaaaaaa"}, {"max_rune", "\xff"},
	{"min_rune", "\U0010FFFF\U0010FFFF\U0010FFFF\U0010FFFF\U0010FFFF\U0010FFFF"},
	{"drop_space", "   abc    123   "}, {"drop_space", "   "}, {"drop_non_ascii", "Hello, 세계"},
	{"drop_non_ascii", "a\xffb"}, {"swap_ends", "\u0080\U0010FFFF"},
	{"swap_ends", "\U0010FFFF\u0080"}, {"to_invalid", "axbyc"},
}

// cstrs returns parts as a so_strings literal.
func cstrs(parts []string) string {
	if len(parts) == 0 {
		return "{NULL, 0, 0}"
	}
	var es []string
	for _, e := range parts {
		es = append(es, cstr(e))
	}
	return fmt.Sprintf("{(so_string[]){%s}, %d, %d}", strings.Join(es, ", "), len(es), len(es))
}

// cstr returns s as a so_string literal.
func cstr(s string) string {
	var b strings.Builder
	b.WriteByte('"')
	for i := 0; i < len(s); i++ {
		c := s[i]
		switch {
		case c == '"' || c == '\\' || c == '?':
			fmt.Fprintf(&b, "\\%c", c)
		case c >= 0x20 && c < 0x7f:
			b.WriteByte(c)
		default:
			fmt.Fprintf(&b, "\\%03o", c)
		}
	}
	b.WriteByte('"')
	return "so_str(" + b.String() + ")"
}

func write(dir, name string, rows []string) {
	head := "// Code generated by gen/strings from Go's strings. DO NOT EDIT.\n"
	data := head + strings.Join(rows, "\n") + "\n"
	if err := os.WriteFile(filepath.Join(dir, name), []byte(data), 0o644); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}

func main() {
	dir := os.Args[1]

	// Index, last index and count: {s, sep, index, last_index, count}.
	var idx []string
	seen := map[[2]string]bool{}
	for _, p := range append(slices.Clone(pairs), rabinKarp()...) {
		if seen[p] {
			continue
		}
		seen[p] = true
		s, sep := p[0], p[1]
		idx = append(idx, fmt.Sprintf("{%s, %s, %d, %d, %d},", cstr(s), cstr(sep),
			strings.Index(s, sep), strings.LastIndex(s, sep), strings.Count(s, sep)))
	}
	write(dir, "index.inc", idx)

	// Index byte: {s, c, index_byte, last_index_byte} for every byte of s and
	// a few bytes not in s.
	var ib []string
	done := map[string]bool{}
	for _, p := range pairs {
		s := p[0]
		if done[s] {
			continue
		}
		done[s] = true
		cs := []byte{0, 'a', 0xff}
		cs = append(cs, s...)
		slices.Sort(cs)
		for _, c := range slices.Compact(cs) {
			ib = append(ib, fmt.Sprintf("{%s, %#x, %d, %d},", cstr(s), c,
				strings.IndexByte(s, c), strings.LastIndexByte(s, c)))
		}
	}
	write(dir, "index_byte.inc", ib)

	// Compare: {a, b, compare}.
	var cmp []string
	for _, p := range compares {
		cmp = append(cmp, fmt.Sprintf("{%s, %s, %d},", cstr(p[0]), cstr(p[1]), strings.Compare(p[0], p[1])))
	}
	write(dir, "compare.inc", cmp)

	// Index rune: {s, r, index_rune}.
	var ir []string
	for _, tt := range runeTests {
		ir = append(ir, fmt.Sprintf("{%s, %#x, %d},", cstr(tt.s), tt.r, strings.IndexRune(tt.s, tt.r)))
	}
	write(dir, "index_rune.inc", ir)

	// Index any: {s, chars, index_any, last_index_any}.
	var ia []string
	for _, p := range anyTests {
		ia = append(ia, fmt.Sprintf("{%s, %s, %d, %d},", cstr(p[0]), cstr(p[1]),
			strings.IndexAny(p[0], p[1]), strings.LastIndexAny(p[0], p[1])))
	}
	write(dir, "index_any.inc", ia)

	// Trim: {s, cutset, trim, trim_left, trim_right}.
	var tr []string
	for _, p := range trimTests {
		tr = append(tr, fmt.Sprintf("{%s, %s, %s, %s, %s},", cstr(p[0]), cstr(p[1]),
			cstr(strings.Trim(p[0], p[1])), cstr(strings.TrimLeft(p[0], p[1])),
			cstr(strings.TrimRight(p[0], p[1]))))
	}
	write(dir, "trim.inc", tr)

	// Trim space: {s, trim_space}.
	var ts []string
	for _, s := range trimSpaceTests {
		ts = append(ts, fmt.Sprintf("{%s, %s},", cstr(s), cstr(strings.TrimSpace(s))))
	}
	write(dir, "trim_space.inc", ts)

	// Prefix and suffix: {s, affix, has_prefix, has_suffix, trim_prefix, trim_suffix}.
	var px []string
	for _, p := range prefixTests {
		px = append(px, fmt.Sprintf("{%s, %s, %t, %t, %s, %s},", cstr(p[0]), cstr(p[1]),
			strings.HasPrefix(p[0], p[1]), strings.HasSuffix(p[0], p[1]),
			cstr(strings.TrimPrefix(p[0], p[1])), cstr(strings.TrimSuffix(p[0], p[1]))))
	}
	write(dir, "prefix.inc", px)

	// Cut: {s, sep, before, after, found}.
	var ct []string
	for _, p := range cutTests {
		before, after, found := strings.Cut(p[0], p[1])
		ct = append(ct, fmt.Sprintf("{%s, %s, %s, %s, %t},", cstr(p[0]), cstr(p[1]),
			cstr(before), cstr(after), found))
	}
	write(dir, "cut.inc", ct)

	// Func: {f, s, trim, trim_left, trim_right, index, last_index}.
	var fn []string
	for _, p := range funcTests {
		f := predicates[p[0]]
		fn = append(fn, fmt.Sprintf("{%s, %s, %s, %s, %s, %d, %d},", p[0], cstr(p[1]),
			cstr(strings.TrimFunc(p[1], f)), cstr(strings.TrimLeftFunc(p[1], f)),
			cstr(strings.TrimRightFunc(p[1], f)), strings.IndexFunc(p[1], f),
			strings.LastIndexFunc(p[1], f)))
	}
	write(dir, "func.inc", fn)

	// Equal fold: {s, t, equal_fold}.
	var ef []string
	addFold := func(s, t string) {
		ef = append(ef, fmt.Sprintf("{%s, %s, %t},", cstr(s), cstr(t), strings.EqualFold(s, t)))
	}
	for _, p := range foldTests {
		addFold(p[0], p[1])
		addFold(p[1], p[0])
	}
	for _, a := range foldRunes {
		for _, b := range foldRunes {
			addFold(a, b)
			addFold("x"+a+"y", "X"+b+"Y")
		}
	}
	write(dir, "equal_fold.inc", ef)

	// Repeat: {s, count, repeat}.
	var rp []string
	for _, tt := range repeatTests {
		rp = append(rp, fmt.Sprintf("{%s, %d, %s},", cstr(tt.s), tt.count, cstr(strings.Repeat(tt.s, tt.count))))
	}
	write(dir, "repeat.inc", rp)

	// Replace: {s, old, new, n, replace}.
	var rl []string
	for _, tt := range replaceTests {
		rl = append(rl, fmt.Sprintf("{%s, %s, %s, %d, %s},", cstr(tt.s), cstr(tt.old), cstr(tt.new),
			tt.n, cstr(strings.Replace(tt.s, tt.old, tt.new, tt.n))))
	}
	write(dir, "replace.inc", rl)

	// Join: {elems, sep, join}, where elems is a so_strings literal.
	var jn []string
	for _, tt := range joinTests {
		jn = append(jn, fmt.Sprintf("{%s, %s, %s},", cstrs(tt.elems), cstr(tt.sep), cstr(strings.Join(tt.elems, tt.sep))))
	}
	write(dir, "join.inc", jn)

	// Split: {s, sep, split, split_after}.
	var sp []string
	for _, p := range splitTests {
		s, sep := p[0], p[1]
		sp = append(sp, fmt.Sprintf("{%s, %s, %s, %s},", cstr(s), cstr(sep),
			cstrs(slices.Collect(strings.SplitSeq(s, sep))), cstrs(slices.Collect(strings.SplitAfterSeq(s, sep)))))
	}
	write(dir, "split.inc", sp)

	// Fields: {f, s, fields}, with f = NULL for fields_seq.
	var fl []string
	for _, s := range fieldsTests {
		fl = append(fl, fmt.Sprintf("{NULL, %s, %s},", cstr(s), cstrs(slices.Collect(strings.FieldsSeq(s)))))
	}
	for _, p := range funcTests {
		f := predicates[p[0]]
		fl = append(fl, fmt.Sprintf("{%s, %s, %s},", p[0], cstr(p[1]), cstrs(slices.Collect(strings.FieldsFuncSeq(p[1], f)))))
	}
	write(dir, "fields.inc", fl)

	// Lines: {s, lines}.
	var ln []string
	for _, s := range linesTests {
		ln = append(ln, fmt.Sprintf("{%s, %s},", cstr(s), cstrs(slices.Collect(strings.Lines(s)))))
	}
	write(dir, "lines.inc", ln)

	// Runes: {s, n, offsets, runes}, from a for-range loop.
	var rn []string
	for _, s := range runesTests {
		var is, rs []string
		for i, r := range s {
			is = append(is, fmt.Sprint(i))
			rs = append(rs, fmt.Sprintf("0x%X", r))
		}
		if len(is) == 0 {
			rn = append(rn, fmt.Sprintf("{%s, 0, NULL, NULL},", cstr(s)))
			continue
		}
		rn = append(rn, fmt.Sprintf("{%s, %d, (so_int[]){%s}, (so_rune[]){%s}},", cstr(s), len(is),
			strings.Join(is, ", "), strings.Join(rs, ", ")))
	}
	write(dir, "runes.inc", rn)

	// Case: {s, to_upper, to_lower, to_title}.
	var cs []string
	for _, s := range caseTests {
		cs = append(cs, fmt.Sprintf("{%s, %s, %s, %s},", cstr(s), cstr(strings.ToUpper(s)),
			cstr(strings.ToLower(s)), cstr(strings.ToTitle(s))))
	}
	write(dir, "case.inc", cs)

	// Map: {mapping, s, map}.
	var mp []string
	for _, p := range mapTests {
		mp = append(mp, fmt.Sprintf("{%s, %s, %s},", p[0], cstr(p[1]), cstr(strings.Map(mappings[p[0]], p[1]))))
	}
	write(dir, "map.inc", mp)
}
