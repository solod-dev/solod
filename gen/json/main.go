// Command json generates test vectors for so/json from Go's encoding/json:
//
//   - valid.inc: {input, valid} pairs verified with encoding/json.Valid.
//   - strings.inc: {json_raw, decoded, encoded} pairs verified with
//     encoding/json.Unmarshal and encoding/json.Encoder (SetEscapeHTML(false)).
//   - numbers.inc: {json_raw, int_ok, i64, uint_ok, u64, float_ok, f64_bits}
//     pairs verified with encoding/json.Valid + strconv.
//
// Usage: go run ./json <outdir>
package main

import (
	"bytes"
	"encoding/json"
	"fmt"
	"math"
	"os"
	"path/filepath"
	"strconv"
	"strings"
)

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

func validRows() []string {
	inputs := []string{
		// Primitives
		"null",
		"true",
		"false",
		"0",
		"-0",
		"42",
		"-42",
		"0.5",
		"-0.125",
		"1e10",
		"1E+10",
		"1e-10",
		"123.456e-7",
		`""`,
		`"hello"`,
		`"a\"b\\c\/d\be\ff\ng\rh\ti"`,
		`"\u0041\u00e9\u4e2d\uD83D\uDE01"`,
		// Containers and whitespace
		"{}",
		"[]",
		" \t\r\n { \t\r\n } \t\r\n ",
		"[1, 2, 3]",
		`{"a":1,"b":[true,false,null,{"c":"d"}]}`,
		`{"dup":1,"dup":2}`,
		`[[[]]]`,
		`{"a":{"b":{"c":{}}}}`,
		// Invalid: empty / whitespace
		"",
		"   \t\r\n  ",
		// Invalid: trailing garbage / multiple roots
		"true false",
		"1 2",
		"{} []",
		`{"a":1} trailing`,
		"01",
		"-01",
		// Invalid: literals
		"tru",
		"truee",
		"fals",
		"nul",
		"True",
		"FALSE",
		"NULL",
		"undefined",
		"NaN",
		"Infinity",
		"-Infinity",
		// Invalid: numbers
		"-",
		"+1",
		".5",
		"1.",
		"1.e5",
		"1e",
		"1e+",
		"1e-",
		"0x10",
		"--1",
		"1..2",
		// Invalid: strings
		`"unterminated`,
		`"line\nbreak` + "\n" + `"`,
		"\"raw\tcontrol\"",
		"\"raw\x00nul\"",
		"\"raw\x1fus\"",
		`'single'`,
		`"\a"`,
		`"\x41"`,
		`"\u123"`,
		`"\u123g"`,
		`"\`,
		// Invalid: containers & separators
		"{",
		"}",
		"[",
		"]",
		"{]",
		"[}",
		"[1,]",
		"[,1]",
		"[1,,2]",
		"[1 2]",
		`{"a"}`,
		`{"a":}`,
		`{"a":1,}`,
		`{,"a":1}`,
		`{"a":1 "b":2}`,
		`{1:2}`,
		`{true:1}`,
		`{null:1}`,
		`{a:1}`,
		`{"a":1::2}`,
		`{"a":1,, "b":2}`,
		`[1,2`,
		`{"a":1`,
		`{"a":[1,2}}`,
	}

	var rows []string
	for _, in := range inputs {
		v := json.Valid([]byte(in))
		rows = append(rows, fmt.Sprintf("{%s, %t},", cstr(in), v))
	}
	return rows
}

func marshalNoHTML(s string) string {
	var buf bytes.Buffer
	enc := json.NewEncoder(&buf)
	enc.SetEscapeHTML(false)
	if err := enc.Encode(s); err != nil {
		panic(err)
	}
	out := buf.Bytes()
	return string(out[:len(out)-1]) // strip trailing newline
}

func stringRows() []string {
	raws := []string{
		`""`,
		`"hello"`,
		`"hello, world!"`,
		`"\"\\\/\b\f\n\r\t"`,
		`"\u0000\u0001\u0007\u0008\u0009\u000a\u000c\u000d\u001f"`,
		`"\u0020\u0041\u007e\u007f"`,
		`"\u0080\u00e9\u07ff"`,
		`"\u0800\u4e2d\uffff"`,
		`"\u00aB\u00Cd\u00eF"`,
		`"\uD83D\uDE01"`,
		`"\ud83d\ude01"`,
		`"\uD800\uDC00"`,
		`"\uDBFF\uDFFF"`,
		`"prefix-\uD83D\uDE01-middle-\n-suffix"`,
		`"café 日本語 😀"`,
		`"<script>&amp;</script>"`,
		`"a\/b\/c"`,
	}
	var allCtrl strings.Builder
	allCtrl.WriteByte('"')
	for c := 0; c < 0x20; c++ {
		fmt.Fprintf(&allCtrl, `\u%04x`, c)
	}
	allCtrl.WriteByte('"')
	raws = append(raws, allCtrl.String())

	// Long string crossing both streaming buffer compaction and encoder 512-byte buffer.
	longPlain := `"` + strings.Repeat("abcdefghij0123456789", 40) + `"`
	longEsc := `"` + strings.Repeat(`a\"b\nc\\d\te`, 60) + `"`
	raws = append(raws, longPlain, longEsc)

	var rows []string
	for _, raw := range raws {
		var dec string
		if err := json.Unmarshal([]byte(raw), &dec); err != nil {
			panic(fmt.Sprintf("unmarshal %q: %v", raw, err))
		}
		enc := marshalNoHTML(dec)
		rows = append(rows, fmt.Sprintf("{%s, %s, %s},", cstr(raw), cstr(dec), cstr(enc)))
	}
	return rows
}

func numberRows() []string {
	nums := []string{
		"0",
		"-0",
		"1",
		"-1",
		"42",
		"-42",
		"9223372036854775807",   // INT64_MAX
		"-9223372036854775808",  // INT64_MIN
		"9223372036854775808",   // INT64_MAX + 1 (valid uint64)
		"18446744073709551615",  // UINT64_MAX
		"18446744073709551616",  // UINT64_MAX + 1 (float only)
		"-9223372036854775809",  // INT64_MIN - 1 (float only)
		"0.0",
		"-0.0",
		"0.5",
		"-0.125",
		"3.141592653589793",
		"1e0",
		"1e2",
		"1.5e-3",
		"1.7976931348623157e+308", // MaxFloat64
		"5e-324",                  // SmallestNonzeroFloat64
		"1e309",                   // float overflow
		"-1e309",                  // float underflow/overflow
		"1e-400",                  // underflows to 0.0 (strconv.ErrRange)
	}

	var rows []string
	for _, raw := range nums {
		if !json.Valid([]byte(raw)) {
			panic("invalid number: " + raw)
		}
		iv, ierr := strconv.ParseInt(raw, 10, 64)
		uv, uerr := strconv.ParseUint(raw, 10, 64)
		fv, ferr := strconv.ParseFloat(raw, 64)
		iok := ierr == nil
		uok := uerr == nil
		fok := ferr == nil
		if !iok {
			iv = 0
		}
		if !uok {
			uv = 0
		}
		var fbits uint64
		if fok {
			fbits = math.Float64bits(fv)
		}
		// Avoid C literal overflow for INT64_MIN (-9223372036854775808).
		ivStr := fmt.Sprintf("INT64_C(%d)", iv)
		if iv == math.MinInt64 {
			ivStr = "INT64_MIN"
		}
		rows = append(rows, fmt.Sprintf("{%s, %t, %s, %t, UINT64_C(%d), %t, UINT64_C(0x%016x)},",
			cstr(raw), iok, ivStr, uok, uv, fok, fbits))
	}
	return rows
}

func write(dir, name string, rows []string) {
	head := "// Code generated by gen/json from Go's encoding/json. DO NOT EDIT.\n"
	data := head + strings.Join(rows, "\n") + "\n"
	if err := os.WriteFile(filepath.Join(dir, name), []byte(data), 0o644); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}

func main() {
	dir := os.Args[1]
	if err := os.MkdirAll(dir, 0o755); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	write(dir, "valid.inc", validRows())
	write(dir, "strings.inc", stringRows())
	write(dir, "numbers.inc", numberRows())
}
