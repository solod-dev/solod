// Command fmt generates test vectors for so/fmt by running Go's fmt.Sprintf
// over a corpus of formats and arguments. The corpus is based on the tables
// in Go's fmt_test.go (Copyright 2009 The Go Authors, BSD license),
// restricted to the kinds so/fmt supports: int, uint, string and bool, plus
// nil, which so/fmt writes as a NULL error.
//
// Usage: go run ./fmt <outdir>
package main

import (
	"fmt"
	"math"
	"os"
	"path/filepath"
	"strings"
)

type test struct {
	format string
	args   []any
}

func t(format string, args ...any) test { return test{format, args} }

var tests = []test{
	// Basics.
	t("%d", 12345), t("%v", 12345), t("%t", true), t("%v", false),
	t("%s", "abc"), t("%v", "abc"), t("%v", uint(7)),
	t("no args"), t(""), t("%%"), t("%5%"), t("100%% done"),

	// Strings in hex.
	t("%x", "abc"), t("%x", "\xff\xf0\x0f\xff"), t("%X", "\xff\xf0\x0f\xff"),
	t("%x", ""), t("% x", ""), t("%#x", ""), t("%# x", ""),
	t("%x", "xyz"), t("%X", "xyz"), t("% x", "xyz"), t("% X", "xyz"),
	t("%#x", "xyz"), t("%#X", "xyz"), t("%# x", "xyz"), t("%# X", "xyz"),
	t("%2x", ""), t("%#2x", ""), t("% 02x", ""), t("%# 02x", ""), t("%-2x", ""), t("%-02x", ""),
	t("%8x", "\xab"), t("% 8x", "\xab"), t("%#8x", "\xab"), t("%# 8x", "\xab"),
	t("%08x", "\xab"), t("% 08x", "\xab"), t("%#08x", "\xab"), t("%# 08x", "\xab"),
	t("%10x", "\xab\xcd"), t("% 10x", "\xab\xcd"), t("%#10x", "\xab\xcd"), t("%# 10x", "\xab\xcd"),
	t("%010x", "\xab\xcd"), t("% 010x", "\xab\xcd"), t("%#010x", "\xab\xcd"), t("%# 010x", "\xab\xcd"),
	t("%-10X", "\xab"), t("% -010X", "\xab"), t("%#-10X", "\xab\xcd"), t("%# -010X", "\xab\xcd"),
	t("%.5x", "abcdefghijklmnopqrstuvwxyz"), t("%.0x", "abc"), t("%4.1x", "abc"),

	// Characters.
	t("%c", uint('x')), t("%c", 0x672c), t("%c", '日'), t("%.0c", '⌘'),
	t("%3c", '⌘'), t("%-3c", '⌘'), t("%c", uint64(0x100000000)), t("%c", '\U0010ffff'),
	t("%c", -1), t("%c", 0xDC80), t("%c", int64(0xFFFFFFFFF)), t("%c", uint64(0xFFFFFFFFF)),
	t("%20c", 'x'), t("%-20c", 'x'), t("%05c", 'x'), t("%c", 0x110000),

	// Strings with width and precision.
	t("%5s", "abc"), t("%2s", "\u263a"), t("%-5s", "abc"), t("%05s", "abc"),
	t("%5s", "abcdefghijklmnopqrstuvwxyz"), t("%.5s", "abcdefghijklmnopqrstuvwxyz"),
	t("%.0s", "日本語日本語"), t("%.5s", "日本語日本語"), t("%.10s", "日本語日本語"),
	t("%.5s", "qwertyuiop"), t("%0-5s", "abc"), t("%-05s", "abc"), t("%.2s", "a\xffb\xfec"),
	t("%6.2s", "日本語"), t("%-6.2s|", "日本語"), t("%v", ""), t("%3v|", ""),

	// Integers.
	t("%d", uint(12345)), t("%d", int(-12345)), t("%d", ^uint64(0)), t("%d", int64(-1<<63)),
	t("%.d", 0), t("%.0d", 0), t("%5.0d|", 0), t("%-5.0d|", 0), t("%05.0d|", 0),
	t("% d", 12345), t("%+d", 12345), t("%+d", -12345), t("% d", -12345), t("%+ d", 1),
	t("%b", 7), t("%b", -6), t("%#b", 7), t("%#b", -6), t("%b", ^uint64(0)), t("%b", int64(-1<<63)),
	t("%o", 01234), t("%o", -01234), t("%#o", 01234), t("%#o", -01234),
	t("%O", 01234), t("%O", -01234), t("%o", ^uint64(0)), t("%#o", 0), t("%#O", 8), t("%#.3o", 1),
	t("%#X", 0), t("%x", 0x12abcdef), t("%X", 0x12abcdef), t("%X", ^uint64(0)), t("%#x", -255),
	t("%.20b", 7), t("%10d", 12345), t("%10d", -12345), t("%+10d", 12345),
	t("%010d", 12345), t("%010d", -12345), t("%-010d|", -12345), t("%+010d", 1), t("% 010d", 1),
	t("%068d", 1), t("%068d", -1), t("%#.68x", 42), t("%.68d", -42), t("%+.68d", 42),
	t("% .68d", 42), t("% +.68d", 42), t("%#08x", 255), t("%#-8x|", 255), t("%8.3d", 7),
	t("%08.3d", -7), t("%-8.3d|", 7), t("%v", -5), t("%+v", 5), t("%#v", 5), t("% v", 5),
	t("%x", uint(1<<63)), t("%d", int64(1<<63-1)),

	// Unicode format.
	t("%U", 0), t("%U", -1), t("%U", '\n'), t("%#U", '\n'), t("%+U", 'x'), t("%# U", 'x'),
	t("%#.2U", 'x'), t("%U", '\u263a'), t("%#U", '\u263a'), t("%U", '\U0001D6C2'),
	t("%#U", '\U0001D6C2'), t("%.68U", uint(42)), t("%#.68U", '日'), t("%#U", ' '),
	t("%#U", '\u00a0'), t("%#U", 0x110000), t("%10U|", 'x'), t("%-10U|", 'x'), t("%010U", 'x'),
	t("%#12U|", '日'), t("%#-12U|", '日'), t("%#U", 0xD800), t("%#U", 0x7), t("%#U", 0x7f), t("%#U", 0x9f),
	t("%#U", uint64(0x100000041)), t("%U", uint64(0x123456789)),

	// Booleans.
	t("%t", false), t("%6t|", true), t("%-6t|", true), t("%06t", true), t("%.2t", true),

	// Bad verbs and errors.
	t("%d", "hi"), t("%s", 5), t("%t", 1), t("%d", true), t("%x", true), t("%p", 27),
	t("%p", "x"), t("%q", true), t("%☠", int(0)), t("%☠", uint(0)), t("%☠", "hello"),
	t("%z", false), t("%+z", 5), t("%5z|", "ab"), t("%e", 1), t("%d", nil),
	t("%v", nil), t("%s", nil), t("%5v|", nil), t("%-5v|", nil),
	t("", 2), t("no args", "hello"), t("%s %", "hello"), t("%s %.2", "hello"),
	t("%d %d", 1), t("hi%d"), t("%!"), t("%d", 1, "x", true, nil, uint(2)), t("%", 1),
	t("%017091901790959340919092959340919017929593813360", 0),
	t("%184467440737095516170v", 0), t("%.", 3), t("%-", 3), t("%#", 3), t("%5", 3), t("%.5", 3),
	t("%.184467440737095516170d", 3),

	// Argument indices (reorderTests).
	t("%[1]d", 1), t("%[2]d", 2, 1), t("%[2]d %[1]d", 1, 2), t("%[2]*[1]d", 2, 5),
	t("%d %d %d %#[1]o %#o %#o", 11, 12, 13),
	t("%[d", 2, 1), t("%]d", 2, 1), t("%[]d", 2, 1), t("%[-3]d", 2, 1), t("%[99]d", 2, 1),
	t("%[3]", 2, 1), t("%[1].2d", 5, 6), t("%[1]2d", 2, 1), t("%3.[2]d", 7), t("%.[2]d", 7),
	t("%d %d %d %#[1]o %#o %#o %#o", 11, 12, 13), t("%[5]d %[2]d %d", 1, 2, 3),
	t("%d %[3]d %d", 1, 2), t("%.[]"), t("%.-3d", 42), t("%2147483648d", 42),
	t("%-2147483648d", 42), t("%.2147483648d", 42), t("%[1]*.[2]*[3]d", 8, 3, 42),
	t("%[1]*.[2]*[3]d|%[1]d", 8, 3, 42), t("%[0]d", 1), t("%[1]d", 1, 2), t("%[1]", 1),
	t("%[", 1), t("%[1x]d", 1), t("%[x]d", 1), t("%[1]]d", 1), t("%[1", 1), t("%[1]x %[1]X %[1]o", 255), t("%[2]s %s", "a", "b", "c"),
	t("%[184467440737095516170]d", 1), t("%[1]*d", 4), t("%[1]*[3]d", 4, 2),

	// Width and precision from arguments (startests).
	t("%*d", 4, 42), t("%-*d", 4, 42), t("%*d", -4, 42), t("%-*d", -4, 42), t("%.*d", 4, 42),
	t("%*.*d", 8, 4, 42), t("%0*d", 4, 42), t("%0*d", uint(4), 42), t("%0*d", uint64(4), 42),
	t("%0*d", '\x04', 42), t("%0*d", -4, 42),
	t("%*d", nil, 42), t("%*d", int(1e7), 42), t("%*d", int(-1e7), 42), t("%.*d", nil, 42),
	t("%.*d", -1, 42), t("%.*d", int(1e7), 42), t("%.*d", uint(1e7), 42),
	t("%.*d", uint64(1<<63), 42), t("%.*d", uint64(1<<64-1), 42), t("%*d", 5, "foo"),
	t("%*% %d", 20, 5), t("%*", 4), t("%*d", "x", 42), t("%*d", true, 42),
	t("%.*s", 2, "abc"), t("%*s", 4), t("%.*d", 0, 0), t("%*d", 1000001, 42),
	t("%*d", 1.5, 42), t("%.*d", 1.0, 42),

	// Integer width and precision combined.
	t("%20.8d", 1234), t("%20.8d", -1234), t("%020.8d", 1234), t("%020.8d", -1234),
	t("%-20.8d", 1234), t("%-20.8d", -1234), t("%-#20.8x", 0x1234abc),
	t("%-#20.8X", 0x1234abc), t("%-#20.8o", 01234), t("%#14.6U", '⌘'),
	t("%#-14.6U", '⌘'), t("%#014.6U", '⌘'), t("%#-014.6U", '⌘'),

	// Floats.
	t("%+.3e", 0.0), t("%+.3e", 1.0), t("%+.3x", 0.0), t("%+.3x", 1.0), t("%+.3f", -1.0),
	t("%+.3F", -1.0), t("%+07.2f", 1.0), t("%+07.2f", -1.0),
	t("%-07.2f", 1.0), t("%-07.2f", -1.0), t("%+-07.2f", 1.0), t("%+-07.2f", -1.0),
	t("%-+07.2f", 1.0), t("%-+07.2f", -1.0), t("%+10.2f", +1.0), t("%+10.2f", -1.0),
	t("% .3E", -1.0), t("% .3e", 1.0), t("% .3X", -1.0), t("% .3x", 1.0), t("%+.3g", 0.0),
	t("%+.3g", 1.0), t("%+.3g", -1.0), t("% .3g", -1.0), t("% .3g", 1.0),
	t("%b", 1.0), t("%#g", 1e-323), t("%#g", -1.0), t("%#g", 1.1),
	t("%#g", 123456.0), t("%#g", 1234567.0), t("%#g", 1230000.0), t("%#g", 1000000.0),
	t("%#.0f", 1.0), t("%#.0e", 1.0), t("%#.0x", 1.0), t("%#.0g", 1.0), t("%#.0g", 1100000.0),
	t("%#.4f", 1.0), t("%#.4e", 1.0), t("%#.4x", 1.0), t("%#.4g", 1.0), t("%#.4g", 100000.0),
	t("%#.4g", 1.234), t("%#.4g", 0.1234), t("%#.4g", 1.23), t("%#.4g", 0.123),
	t("%#.4g", 1.2), t("%#.4g", 0.12), t("%#.4g", 10.2), t("%#.4g", 0.0), t("%#.4g", 0.012),
	t("%#.0f", 123.0), t("%#.0e", 123.0), t("%#.0x", 123.0), t("%#.0g", 123.0),
	t("%#.4f", 123.0), t("%#.4e", 123.0), t("%#.4x", 123.0), t("%#.4g", 123.0),
	t("%#.4g", 123000.0), t("%#9.4g", 1.0), t("%#b", 1.0),
	t("%.4b", -1.0), t("%.68f", 1.0), t("%.68f", -1.0), t("%#.4X", 1.0), t("%#X", 1.0),
	t("%#x", 1.0), t("%#.4E", 1.0), t("%#G", 1.0), t("%#F", 1.0), t("%#e", 0.0),
	t("%f", math.Inf(1)), t("%.1f", math.Inf(-1)), t("% f", math.NaN()),
	t("%20f", math.Inf(1)), t("% 20F", math.Inf(1)), t("% 20e", math.Inf(-1)),
	t("% 20x", math.Inf(-1)), t("%+20E", math.Inf(-1)), t("%+20X", math.Inf(-1)),
	t("% +20g", math.Inf(-1)), t("%+-20G", math.Inf(1)), t("%20e", math.NaN()),
	t("%20x", math.NaN()), t("% +20E", math.NaN()), t("% +20X", math.NaN()),
	t("% -20g", math.NaN()), t("%+-20G", math.NaN()), t("%+020e", math.Inf(1)),
	t("%+020x", math.Inf(1)), t("%-020f", math.Inf(-1)), t("%-020E", math.NaN()),
	t("%-020X", math.NaN()), t("%v", math.NaN()), t("%+v", math.NaN()), t("%v", math.Inf(1)),
	t("%e", 1.0), t("%e", 1234.5678e3), t("%e", 1234.5678e-8), t("%e", -7.0), t("%e", -1e-9),
	t("%f", 1234.5678e3), t("%f", 1234.5678e-8), t("%f", -7.0), t("%f", -1e-9),
	t("%g", 1234.5678e3), t("%g", 1234.5678e-8),
	t("%g", -7.0), t("%g", -1e-9), t("%E", 1.0),
	t("%E", 1234.5678e3), t("%E", 1234.5678e-8), t("%E", -7.0), t("%E", -1e-9),
	t("%G", 1234.5678e3), t("%G", 1234.5678e-8),
	t("%G", -7.0), t("%G", -1e-9),
	t("%20.6e", 1.2345e3), t("%20.6e", 1.2345e-3), t("%20e", 1.2345e3), t("%20e", 1.2345e-3),
	t("%20.8e", 1.2345e3), t("%20f", 1.23456789e3), t("%20f", 1.23456789e-3),
	t("%20f", 12345678901.23456789), t("%-20f", 1.23456789e3), t("%20.8f", 1.23456789e3),
	t("%20.8f", 1.23456789e-3), t("%g", 1.23456789e3), t("%g", 1.23456789e-3),
	t("%g", 1.23456789e20), t("%v", 1.2345678),
	t("%v", float64(float32(0.1))), t("%#v", 1.0),
	t("%#v", 1000000.0), t("%+v", 1.5), t("%v", -0.0),
	t("%v", 1e21), t("%v", 1e20), t("%v", 5e-324), t("%v", math.MaxFloat64),

	t("%x", 1.5), t("%X", -1.5), t("%x", 5e-324), t("%.0x", 1.5),
	t("%.2f", 1.0), t("%.2f", -1.0), t("% .2f", 1.0), t("% .2f", -1.0), t("%+.2f", 1.0),
	t("%+.2f", -1.0), t("%7.2f", 1.0), t("%7.2f", -1.0), t("% 7.2f", 1.0), t("% 7.2f", -1.0),
	t("%+7.2f", 1.0), t("%+7.2f", -1.0), t("% +7.2f", 1.0), t("% +7.2f", -1.0),
	t("%07.2f", 1.0), t("%07.2f", -1.0), t("% 07.2f", 1.0), t("% 07.2f", -1.0),
	t("%+07.2f", 1.0), t("%+07.2f", -1.0), t("% +07.2f", 1.0), t("% +07.2f", -1.0),
	t("%-05.1f", 1.0), t("%05.1f|", -1.0), t("%010.3e", -1.0), t("%08g", 1.5),
	t("%.3f", 0.0005), t("%.3f", 0.0015), t("%.0f", 0.5), t("%.0f", 1.5), t("%.0f", 2.5),
	t("%d", 1.5), t("%s", 1.5), t("%t", 2.0), t("%c", 1.5), t("%p", 1.5),
	t("%☠", 1.2345678), t("%5.2v|", 3.14159),
	t("%.3v", 1234.5678), t("%6.2f", 1.0, 2.0), t("%[3]*.[2]*[1]f", 12.0, 2, 6),
	t("%[1]*.[2]*[3]f", 6, 2, 12.0), t("%f %f", 1.5), t("%d %f %s", 1, 2.5, "x"),
	t("%.20f", 0.1), t("%.30e", 0.1), t("%.25g", 0.1), t("%#.25g", 0.5),
	t("%.400f", 1e-300), t("%.50e", 5e-324),

	// Precisions past the exact expansion of a float64.
	t("%.1100f", 5e-324), t("%.1200f", 5e-324), t("%.1200f", -1.5), t("%#.1200f", 0.0),
	t("%.800e", 5e-324), t("%.900e", 5e-324), t("%#.900E", 1.0), t("%.900e", 0.0),
	t("%.1000g", 0.1), t("%#.1000g", 0.1), t("%#.1000G", 1e300), t("%#.1000g", 0.0),
	t("%.16x", 1.5), t("%.20x", 1.5), t("%#.20x", 1.5), t("%.20X", -0.0), t("%#.20X", 1.0),
	t("%.20x", 0.1), t("%.20X", 1.875), t("%#.20X", 1.875), t("%.1000G", 0.1),
	t("%+01300.1200f", 1.0), t("%-1300.1200e|", 1.0),
}

// carg returns a Go value as a fmt_arg initializer.
func carg(v any) string {
	switch v := v.(type) {
	case nil:
		return "{.kind = fmt_kind_error, .e = NULL}"
	case int:
		return fmt.Sprintf("{.kind = fmt_kind_int, .i = %s}", cint(int64(v)))
	case int32:
		return fmt.Sprintf("{.kind = fmt_kind_int, .i = %s}", cint(int64(v)))
	case int64:
		return fmt.Sprintf("{.kind = fmt_kind_int, .i = %s}", cint(v))
	case uint:
		return fmt.Sprintf("{.kind = fmt_kind_uint, .u = %dull}", v)
	case uint64:
		return fmt.Sprintf("{.kind = fmt_kind_uint, .u = %dull}", v)
	case float64:
		return fmt.Sprintf("{.kind = fmt_kind_float, .f = %s}", cfloat(v))
	case string:
		return fmt.Sprintf("{.kind = fmt_kind_string, .s = %s}", cstr(v))
	case bool:
		return fmt.Sprintf("{.kind = fmt_kind_bool, .b = %t}", v)
	}
	panic(fmt.Sprintf("unsupported argument %T", v))
}

// cfloat returns v as an exact C double constant.
func cfloat(v float64) string {
	switch {
	case math.IsNaN(v):
		return "__builtin_nan(\"\")"
	case math.IsInf(v, 1):
		return "__builtin_inf()"
	case math.IsInf(v, -1):
		return "-__builtin_inf()"
	}
	return fmt.Sprintf("%x", v)
}

// cint returns v as a C int64_t constant.
func cint(v int64) string {
	if v == -1<<63 {
		return "INT64_MIN"
	}
	return fmt.Sprintf("%dll", v)
}

// cquote returns s as a C string literal.
func cquote(s string) string {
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
	return b.String()
}

// cstr returns s as a so_string literal.
func cstr(s string) string {
	return "so_str(" + cquote(s) + ")"
}

func write(dir, name string, rows []string) {
	head := "// Code generated by gen/fmt from Go's fmt. DO NOT EDIT.\n"
	data := head + strings.Join(rows, "\n") + "\n"
	if err := os.WriteFile(filepath.Join(dir, name), []byte(data), 0o644); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}

// printTests are argument lists for Sprint and Sprintln.
var printTests = [][]any{
	{},
	{"a"},
	{1},
	{nil},
	{1, 2},
	{"a", "b"},
	{"a", 1},
	{1, "a"},
	{"a", 1, 2, "b"},
	{"<", 1, ">:", 1, 2, 3, "!"},
	{1, true, uint(2), 2.5, nil},
	{"", ""},
	{"", 1, ""},
	{nil, nil},
	{nil, "a", nil},
	{true, false},
	{1.5, "x", math.Copysign(0, -1), 1e21},
	{"x", "\n", "y"},
	{"日本", 7, "語"},
}

func main() {
	dir := os.Args[1]

	// Sprintf: {format, args, want}.
	var rows []string
	for _, tt := range tests {
		args := "{NULL, 0, 0}"
		if len(tt.args) > 0 {
			var as []string
			for _, a := range tt.args {
				as = append(as, carg(a))
			}
			n := len(as)
			args = fmt.Sprintf("{(fmt_arg[]){%s}, %d, %d}", strings.Join(as, ", "), n, n)
		}
		out := fmt.Sprintf(tt.format, tt.args...)
		rows = append(rows, fmt.Sprintf("{%s, %s, %s},", cquote(tt.format), args, cstr(out)))
	}
	write(dir, "sprintf.inc", rows)

	// Sprint and Sprintln: {args, print, println}.
	rows = nil
	for _, args := range printTests {
		cargs := "{NULL, 0, 0}"
		if len(args) > 0 {
			var as []string
			for _, a := range args {
				as = append(as, carg(a))
			}
			n := len(as)
			cargs = fmt.Sprintf("{(fmt_arg[]){%s}, %d, %d}", strings.Join(as, ", "), n, n)
		}
		rows = append(rows, fmt.Sprintf("{%s, %s, %s},", cargs, cstr(fmt.Sprint(args...)), cstr(fmt.Sprintln(args...))))
	}
	write(dir, "sprint.inc", rows)
}
