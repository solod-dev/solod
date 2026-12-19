// Command filepath generates test vectors for so/filepath from Go's
// path/filepath, for the platform it runs on. Run it natively for the Unix
// vectors, and built with GOOS=windows under wine for the Windows ones.
//
// The inputs come from the tables in Go's path/filepath/path_test.go,
// whose location is the first argument, plus generated ones:
//
//   - <os>_path.inc: {path, Clean, Dir, Base, Ext, VolumeName, split dir,
//     split file, IsAbs, ToSlash, FromSlash} for the paths in Go's tables,
//     plus every string of up to 5 bytes over {'/', '\\', '.', 'a', ':', '?'}.
//   - <os>_join.inc: {elems, n, Join} for Go's join tests, plus every list
//     of up to 3 elements from a small set.
//   - <os>_rel.inc: {base, targ, Rel, error} for Go's rel tests, plus every
//     pair from a small set.
//
// Usage: go run ./filepath <path_test.go> <outdir> <os>
package main

import (
	"fmt"
	"go/ast"
	"go/parser"
	"go/token"
	"os"
	"path/filepath"
	"strconv"
	"strings"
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

// words returns every string of up to n bytes over alphabet.
func words(alphabet string, n int) []string {
	out := []string{""}
	prev := []string{""}
	for i := 0; i < n; i++ {
		var next []string
		for _, p := range prev {
			for j := 0; j < len(alphabet); j++ {
				next = append(next, p+alphabet[j:j+1])
			}
		}
		out = append(out, next...)
		prev = next
	}
	return out
}

// tables holds the test tables of Go's path_test.go by name.
type tables map[string][]*ast.CompositeLit

func parseTables(file string) tables {
	f, err := parser.ParseFile(token.NewFileSet(), file, nil, 0)
	if err != nil {
		fail(err)
	}
	t := tables{}
	for _, d := range f.Decls {
		g, ok := d.(*ast.GenDecl)
		if !ok || g.Tok != token.VAR {
			continue
		}
		for _, s := range g.Specs {
			v := s.(*ast.ValueSpec)
			if len(v.Values) != 1 {
				continue
			}
			lit, ok := v.Values[0].(*ast.CompositeLit)
			if !ok {
				continue
			}
			for _, e := range lit.Elts {
				if row, ok := e.(*ast.CompositeLit); ok {
					t[v.Names[0].Name] = append(t[v.Names[0].Name], row)
				}
			}
		}
	}
	return t
}

// str returns the string literal e.
func str(e ast.Expr) string {
	lit, ok := e.(*ast.BasicLit)
	if !ok || lit.Kind != token.STRING {
		fail(fmt.Errorf("not a string literal: %#v", e))
	}
	s, err := strconv.Unquote(lit.Value)
	if err != nil {
		fail(err)
	}
	return s
}

// field returns the i-th string field of each row of the named tables.
func (t tables) field(i int, names ...string) []string {
	var out []string
	for _, name := range names {
		if len(t[name]) == 0 {
			fail(fmt.Errorf("no table %s", name))
		}
		for _, row := range t[name] {
			out = append(out, str(row.Elts[i]))
		}
	}
	return out
}

func pathRows(t tables) []string {
	inputs := t.field(0,
		"cleantests", "nonwincleantests", "wincleantests", "slashtests",
		"unixsplittests", "winsplittests", "exttests",
		"basetests", "winbasetests", "dirtests", "nonwindirtests", "windirtests",
		"isabstests", "winisabstests", "volumenametests")
	inputs = append(inputs, "привет/мир/../файл.txt", `C:\a\\b\..\..\..\c`, "a/\xff/../b\x00c")
	inputs = append(inputs, words(`/\.a:?`, 5)...)
	seen := map[string]bool{}
	var rows []string
	for _, in := range inputs {
		if seen[in] {
			continue
		}
		seen[in] = true
		dir, file := filepath.Split(in)
		rows = append(rows, fmt.Sprintf("{%s, %s, %s, %s, %s, %s, %s, %s, %t, %s, %s},",
			cstr(in), cstr(filepath.Clean(in)), cstr(filepath.Dir(in)), cstr(filepath.Base(in)),
			cstr(filepath.Ext(in)), cstr(in[:len(filepath.VolumeName(in))]), cstr(dir), cstr(file),
			filepath.IsAbs(in), cstr(filepath.ToSlash(in)), cstr(filepath.FromSlash(in))))
	}
	return rows
}

func joinRows(t tables) []string {
	var lists [][]string
	for _, name := range []string{"jointests", "nonwinjointests", "winjointests"} {
		for _, row := range t[name] {
			var elems []string
			for _, e := range row.Elts[0].(*ast.CompositeLit).Elts {
				elems = append(elems, str(e))
			}
			lists = append(lists, elems)
		}
	}
	set := []string{"", "a", "/", `\`, "..", "c:", "??", `b\`}
	for _, x := range set {
		for _, y := range set {
			for _, z := range set {
				lists = append(lists, []string{x, y, z})
			}
		}
	}
	max := 0
	for _, l := range lists {
		max = maxInt(max, len(l))
	}
	if max > 4 {
		fail(fmt.Errorf("join list of %d elements", max))
	}
	var rows []string
	for _, elems := range lists {
		cs := []string{"0"}
		if len(elems) > 0 {
			cs = nil
			for _, e := range elems {
				cs = append(cs, cstr(e))
			}
		}
		rows = append(rows, fmt.Sprintf("{{%s}, %d, %s},",
			strings.Join(cs, ", "), len(elems), cstr(filepath.Join(elems...))))
	}
	return rows
}

func relRows(t tables) []string {
	bases := t.field(0, "reltests", "winreltests")
	targs := t.field(1, "reltests", "winreltests")
	set := []string{"", ".", "..", "a", "a/b", "/", "/a", "../a", `C:\a`, `c:/A/b`, `C:a`, `\\h\s`, `\\h\s\x`}
	for _, b := range set {
		for _, t := range set {
			bases = append(bases, b)
			targs = append(targs, t)
		}
	}
	var rows []string
	for i := range bases {
		rel, err := filepath.Rel(bases[i], targs[i])
		e := "NULL"
		if err != nil {
			e = "&filepath_err_rel"
		}
		rows = append(rows, fmt.Sprintf("{%s, %s, %s, %s},", cstr(bases[i]), cstr(targs[i]), cstr(rel), e))
	}
	return rows
}

func maxInt(a, b int) int {
	if a > b {
		return a
	}
	return b
}

func write(dir, name string, rows []string) {
	head := "// Code generated by gen/filepath from Go's path/filepath. DO NOT EDIT.\n"
	data := head + strings.Join(rows, "\n") + "\n"
	if err := os.WriteFile(filepath.Join(dir, name), []byte(data), 0o644); err != nil {
		fail(err)
	}
}

func fail(err error) {
	fmt.Fprintln(os.Stderr, err)
	os.Exit(1)
}

func main() {
	t := parseTables(os.Args[1])
	dir, osName := os.Args[2], os.Args[3]
	if err := os.MkdirAll(dir, 0o755); err != nil {
		fail(err)
	}
	write(dir, osName+"_path.inc", pathRows(t))
	write(dir, osName+"_join.inc", joinRows(t))
	write(dir, osName+"_rel.inc", relRows(t))
}
