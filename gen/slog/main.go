// Command slog generates test vectors for so/slog from Go's log/slog.
//
// Each case builds a record with a fixed time, has a TextHandler handle it,
// and records the output. Strings are limited to runes that so/strconv's
// IsPrint treats like Go's, so the quoting agrees.
//
// Usage: go run ./slog <outdir>
package main

import (
	"bytes"
	"context"
	"errors"
	"fmt"
	"log/slog"
	"math"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"time"
)

// cstr returns s as a C string literal. Non-printable bytes use 3-digit
// octal escapes, which, unlike \x escapes, cannot swallow the next char.
func cstr(s string) string {
	var b strings.Builder
	b.WriteString(`so_str("`)
	for i := 0; i < len(s); i++ {
		c := s[i]
		switch {
		case c == '"' || c == '\\' || c == '?':
			fmt.Fprintf(&b, `\%c`, c)
		case c >= 0x20 && c < 0x7f:
			b.WriteByte(c)
		default:
			fmt.Fprintf(&b, `\%03o`, c)
		}
	}
	b.WriteString(`")`)
	return b.String()
}

// The errors of the test, by their C names.
var (
	errBoom   = errors.New("boom")
	errSpaced = errors.New("file not found")
)

func cerr(err error) string {
	switch err {
	case nil:
		return "NULL"
	case errBoom:
		return "&err_boom"
	case errSpaced:
		return "&err_spaced"
	}
	panic(err)
}

// tm is a time given as Unix seconds, nanoseconds and offset.
type tm struct {
	sec, nsec int64
	off       int
}

func (t tm) time() time.Time {
	return time.Unix(t.sec, t.nsec).In(time.FixedZone("", t.off))
}

// attr is an attribute of a case. For an error, v is an error or nil.
type attr struct {
	kind string
	key  string
	v    any
}

func (a attr) slog() slog.Attr {
	switch a.kind {
	case "bool":
		return slog.Bool(a.key, a.v.(bool))
	case "duration":
		return slog.Duration(a.key, a.v.(time.Duration))
	case "error":
		return slog.Any(a.key, a.v)
	case "float64":
		return slog.Float64(a.key, a.v.(float64))
	case "int64":
		return slog.Int64(a.key, a.v.(int64))
	case "string":
		return slog.String(a.key, a.v.(string))
	case "time":
		return slog.Time(a.key, a.v.(tm).time())
	case "uint64":
		return slog.Uint64(a.key, a.v.(uint64))
	}
	panic(a.kind)
}

// c returns the attribute as an attr_spec initializer.
func (a attr) c() string {
	head := fmt.Sprintf("{slog_kind_%s, %s", a.kind, cstr(a.key))
	switch a.kind {
	case "bool":
		return fmt.Sprintf("%s, .b = %t}", head, a.v.(bool))
	case "duration":
		return fmt.Sprintf("%s, .i = INT64_C(%d)}", head, int64(a.v.(time.Duration)))
	case "error":
		err, _ := a.v.(error)
		return fmt.Sprintf("%s, .err = %s}", head, cerr(err))
	case "float64":
		return fmt.Sprintf("%s, .u = UINT64_C(0x%x)}", head, math.Float64bits(a.v.(float64)))
	case "int64":
		v := a.v.(int64)
		if v == math.MinInt64 {
			return head + ", .i = INT64_MIN}"
		}
		return fmt.Sprintf("%s, .i = INT64_C(%d)}", head, v)
	case "string":
		return fmt.Sprintf("%s, .s = %s}", head, cstr(a.v.(string)))
	case "time":
		t := a.v.(tm)
		return fmt.Sprintf("%s, .sec = INT64_C(%d), .nsec = %d, .off = %d}", head, t.sec, t.nsec, t.off)
	case "uint64":
		return fmt.Sprintf("%s, .u = UINT64_C(%d)}", head, a.v.(uint64))
	}
	panic(a.kind)
}

func s(key, v string) attr         { return attr{"string", key, v} }
func i(key string, v int64) attr   { return attr{"int64", key, v} }
func u(key string, v uint64) attr  { return attr{"uint64", key, v} }
func f(key string, v float64) attr { return attr{"float64", key, v} }
func b(key string, v bool) attr    { return attr{"bool", key, v} }
func d(key string, v string) attr  { dur, _ := time.ParseDuration(v); return attr{"duration", key, dur} }
func t(key string, v tm) attr      { return attr{"time", key, v} }
func e(key string, v error) attr   { return attr{"error", key, v} }

type testCase struct {
	time  *tm // nil for the zero time
	level slog.Level
	msg   string
	attrs []attr
}

var (
	t0  = &tm{1736937000, 0, 0}                // 2025-01-15T10:30:00Z
	t1  = &tm{1736937000, 123456789, 3 * 3600} // +03:00, .123
	t2  = &tm{1736937000, 999999999, -(7*3600 + 30*60)}
	old = &tm{-1000000000, 5000000, 0} // 1938
)

var long = strings.Repeat("ab cé\xff日=\"\n", 150)

var cases = []testCase{
	{nil, slog.LevelInfo, "hello", nil},
	{t0, slog.LevelInfo, "hello world", []attr{s("user", "john"), i("count", 42)}},
	{t1, slog.LevelWarn, "disk full", []attr{u("free", 0), s("path", "/var")}},
	{t2, slog.LevelError, "x", nil},
	{old, slog.LevelDebug, "old", nil},

	// Levels.
	{nil, slog.LevelDebug - 1, "", nil},
	{nil, slog.LevelDebug - 10, "", nil},
	{nil, slog.LevelInfo + 2, "", nil},
	{nil, slog.LevelInfo - 1, "", nil},
	{nil, slog.LevelWarn + 3, "", nil},
	{nil, slog.LevelError + 1, "", nil},
	{nil, slog.LevelError + 100, "", nil},
	{nil, slog.Level(math.MaxInt32), "", nil},
	{nil, slog.Level(math.MinInt32), "", nil},

	// Quoting of messages, keys and values.
	{nil, 0, "a=b", nil},
	{nil, 0, `say "hi"`, nil},
	{nil, 0, `back\slash`, nil},
	{nil, 0, "tab\there", nil},
	{nil, 0, "line\nbreak", nil},
	{nil, 0, "del\x7f", nil},
	{nil, 0, "ctl\x01", nil},
	{nil, 0, "bad\xffutf8", nil},
	{nil, 0, "trunc\xe6\x97", nil},
	{nil, 0, "repl\uFFFD", nil},
	{nil, 0, "café", nil},
	{nil, 0, "日本語", nil},
	{nil, 0, "emoji😀", nil},
	{nil, 0, "nbsp\u00a0", nil},
	{nil, 0, "shy\u00ad", nil},
	{nil, 0, "c1\u0085", nil},
	{nil, 0, "!#$%&'()*+,-./:;<>?@[]^_`{|}~", nil},
	{nil, 0, "keys", []attr{s("", "v"), s("a b", "v"), s("a=b", "v"), s("é", "v"), s("q\"", "v")}},
	{nil, 0, "strings", []attr{s("empty", ""), s("space", " "), s("eq", "="), s("plain", "abc")}},

	// Kinds.
	{nil, 0, "bools", []attr{b("t", true), b("f", false)}},
	{nil, 0, "ints", []attr{i("zero", 0), i("neg", -7), i("min", math.MinInt64), i("max", math.MaxInt64), u("umax", math.MaxUint64)}},
	{nil, 0, "floats", []attr{f("zero", 0), f("negzero", math.Copysign(0, -1)), f("half", 1.5), f("pi", math.Pi),
		f("big", 1e21), f("small", 1e-7), f("nan", math.NaN()), f("inf", math.Inf(1)), f("ninf", math.Inf(-1))}},
	{nil, 0, "durations", []attr{d("zero", "0s"), d("ns", "1ns"), d("us", "1us"), d("ms", "1.5ms"), d("neg", "-2h3m4s")}},
	{nil, 0, "times", []attr{t("t0", *t0), t("t1", *t1), t("t2", *t2), t("old", *old)}},
	{nil, 0, "errors", []attr{e("nil", nil), e("err", errBoom), e("spaced", errSpaced)}},

	// Records longer than the handler's buffer.
	{t0, 0, long, []attr{s("long", long), s("plain", strings.Repeat("x", 3000))}},
	{nil, 0, strings.Repeat("y", 1008), nil},
	{nil, 0, strings.Repeat("y", 1009), nil},
}

func main() {
	dir := os.Args[1]
	maxAttrs := 0
	rows := []string{"// Code generated by gen/slog from Go's log/slog. DO NOT EDIT."}
	for _, c := range cases {
		for _, a := range c.attrs {
			if str, ok := a.v.(string); ok {
				check(str)
			}
			check(a.key)
		}
		check(c.msg)
		maxAttrs = max(maxAttrs, len(c.attrs))

		var tt time.Time
		ct := "0, 0, 0, true"
		if c.time != nil {
			tt = c.time.time()
			ct = fmt.Sprintf("INT64_C(%d), %d, %d, false", c.time.sec, c.time.nsec, c.time.off)
		}
		r := slog.NewRecord(tt, c.level, c.msg, 0)
		var attrs []string
		for _, a := range c.attrs {
			r.AddAttrs(a.slog())
			attrs = append(attrs, a.c())
		}
		var buf bytes.Buffer
		h := slog.NewTextHandler(&buf, &slog.HandlerOptions{Level: slog.Level(math.MinInt32)})
		if err := h.Handle(context.Background(), r); err != nil {
			panic(err)
		}
		ca := "{{0}}"
		if len(attrs) > 0 {
			ca = "{" + strings.Join(attrs, ", ") + "}"
		}
		rows = append(rows, fmt.Sprintf("{%s, %d, %s, %s, %d, %s},",
			ct, c.level, cstr(c.msg), ca, len(attrs), cstr(buf.String())))
	}
	if maxAttrs > 9 {
		panic("too many attrs: " + strconv.Itoa(maxAttrs))
	}
	data := strings.Join(rows, "\n") + "\n"
	if err := os.WriteFile(filepath.Join(dir, "text.inc"), []byte(data), 0o644); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}

// check panics if s has a rune beyond Latin-1 that Go's strconv.IsPrint
// rejects, where so/strconv differs.
func check(s string) {
	for _, r := range s {
		if r > 0xff && !strconv.IsPrint(r) {
			panic(fmt.Sprintf("%q has non-printable %U", s, r))
		}
	}
}
