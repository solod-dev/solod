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
	case string:
		return fmt.Sprintf("{.kind = fmt_kind_string, .s = %s}", cstr(v))
	case bool:
		return fmt.Sprintf("{.kind = fmt_kind_bool, .b = %t}", v)
	}
	panic(fmt.Sprintf("unsupported argument %T", v))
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
}
