// Command netip generates test vectors for so/netip from Go's net/netip:
//
//   - addr.inc: {in, ok, String, BitLen, flags, As16, Unmap, Next, Prev}
//     for ParseAddr inputs. Inputs with a zone must fail, because so/netip
//     has no zones.
//   - addr_compare.inc: {a, b, Compare} for every pair of a set of addresses.
//   - addr_prefix.inc: {addr, bits, ok, String} for Addr.Prefix.
//   - addr_port.inc: {in, ok, String} for ParseAddrPort inputs.
//   - prefix.inc: {in, ok, String, Bits, Masked, IsSingleIP} for ParsePrefix.
//   - prefix_contains.inc: {prefix, addr, Contains}.
//   - prefix_pairs.inc: {p, o, Overlaps, Compare}.
//
// The zero Addr is written as the empty string, which doesn't parse.
//
// Usage: go run ./netip <outdir>
package main

import (
	"fmt"
	"net/netip"
	"os"
	"path/filepath"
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

var addrInputs = []string{
	// Valid IPv4.
	"0.0.0.0", "1.2.3.4", "127.0.0.1", "127.255.255.255", "255.255.255.255",
	"10.0.0.1", "172.16.0.1", "172.31.255.255", "172.32.0.1", "192.168.1.1",
	"169.254.1.1", "224.0.0.1", "224.0.1.1", "239.255.255.255", "8.8.8.8",
	"100.64.0.1", "192.0.2.1",
	// Valid IPv6.
	"::", "::1", "::2", "fe80::1", "fe80::1cc0:3e8c:119f:c2e1", "febf::1", "fec0::1",
	"2001:db8::1", "2001:DB8::68", "2001:0db8:0000:0000:0000:0000:0000:0068",
	"1:2:3:4:5:6:7:8", "1:2:3:4:5:6:7::", "::2:3:4:5:6:7:8", "1::8",
	"1:0:0:2::3", "1::2:0:0:3", "1:0:0:2:0:0:0:3", "0:0:1::", "1:0:1:0:1:0:1:0",
	"ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff", "fc00::1", "fd12:3456::1", "fe00::1",
	"ff01::1", "ff02::1", "ff02::2", "ff05::1", "ff11::1", "ff12::1",
	"::ffff:1.2.3.4", "::ffff:c000:0280", "::ffff:0:0", "::ffff:127.0.0.1",
	"::ffff:10.1.2.3", "::ffff:169.254.0.1", "::ffff:224.0.0.1", "::ffff:255.255.255.255",
	"::ffff:0.0.0.0", "::1.2.3.4", "1:2:3:4:5:6:1.2.3.4", "1::1.2.3.4",
	"::fffe:1.2.3.4", "0:0:0:0:0:ffff:1.2.3.4", "::ffff:ffff:ffff",
	"64:ff9b::1.2.3.4",
	// Invalid.
	"", " ", "1", "1.2.3", "1.2.3.400", "01.2.3.4", "1.02.3.4", "1.2.3.04", "1.2.3.4.5",
	".1.2.3", "1.2.3.", "1..2.3", "1.2.3.4 ", " 1.2.3.4", "1.2.3.-4", "256.0.0.0",
	"1.2.3.4a", "0x1.2.3.4", "1:2:3:4:5:6:7:8:9", "1:2:3:4:5:6:7", "1::2::3", "::gggg",
	":::", ":1", "1:", "1:::2", "12345::1", "1:2:3:4:5:6:7:8::", "::1:2:3:4:5:6:7:8",
	"1:2:3:4:5:6:7::8", "[::1]", "1.2.3.4:80", "[::1]:80", "1.2.3.0/24", "::/0",
	"::ffff:1.2.3", "::ffff:1.2.3.4.5", "::ffff:01.2.3.4", "1:2:3:4:5:6:7:1.2.3.4",
	"1.2.3.4::", "::1.2.3.4:5", "1:2:3:4:5:1.2.3.4", "ffff::1.2.3.4.", "ffff:1.2.3.4",
	"fe80::1%", "%", "%eth0", "1.2.3.4%eth0", "::ffff:1.2.3.4%", "\xff", "::1\x00",
	// Valid in Go, but with a zone.
	"fe80::1%eth0", "fe80::1%1", "::%x", "::ffff:1.2.3.4%3",
}

func flags(ip netip.Addr) int {
	f := 0
	for i, b := range []bool{
		ip.IsLoopback(), ip.IsMulticast(), ip.IsInterfaceLocalMulticast(),
		ip.IsLinkLocalMulticast(), ip.IsLinkLocalUnicast(), ip.IsGlobalUnicast(),
		ip.IsPrivate(), ip.IsUnspecified(), ip.Is4In6(),
	} {
		if b {
			f |= 1 << i
		}
	}
	return f
}

func bytes16(ip netip.Addr) string {
	a := ip.As16()
	var s []string
	for _, b := range a {
		s = append(s, fmt.Sprintf("%d", b))
	}
	return "{" + strings.Join(s, ", ") + "}"
}

func addrRows() []string {
	var rows []string
	for _, in := range addrInputs {
		ip, err := netip.ParseAddr(in)
		if err != nil || ip.Zone() != "" {
			rows = append(rows, fmt.Sprintf("{.in = %s, .ok = false},", cstr(in)))
			continue
		}
		rows = append(rows, fmt.Sprintf("{%s, true, %s, %d, %d, %s, %s, %s, %s},",
			cstr(in), cstr(ip.String()), ip.BitLen(), flags(ip), bytes16(ip),
			cstr(ip.Unmap().String()), cstr(ip.Next().String()), cstr(ip.Prev().String())))
	}
	return rows
}

// parse parses s, which is a valid address or empty for the zero Addr.
func parse(s string) netip.Addr {
	if s == "" {
		return netip.Addr{}
	}
	return netip.MustParseAddr(s)
}

var compareAddrs = []string{
	"", "0.0.0.0", "1.2.3.4", "1.2.3.5", "255.255.255.255", "::", "::1",
	"::ffff:1.2.3.4", "::ffff:1.2.3.5", "1::", "2001:db8::1", "ffff::",
}

func compareRows() []string {
	var rows []string
	for _, a := range compareAddrs {
		for _, b := range compareAddrs {
			rows = append(rows, fmt.Sprintf("{%s, %s, %d},", cstr(a), cstr(b), parse(a).Compare(parse(b))))
		}
	}
	return rows
}

func addrPrefixRows() []string {
	var rows []string
	addrs := []string{"", "1.2.3.4", "255.255.255.255", "ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff",
		"2001:db8:85a3::8a2e:370:7334", "::ffff:1.2.3.4"}
	for _, a := range addrs {
		for _, bits := range []int{-1, 0, 1, 7, 8, 9, 15, 16, 24, 31, 32, 33, 63, 64, 65, 96, 100, 120, 127, 128, 129} {
			p, err := parse(a).Prefix(bits)
			rows = append(rows, fmt.Sprintf("{%s, %d, %t, %s},", cstr(a), bits, err == nil, cstr(p.String())))
		}
	}
	return rows
}

var addrPortInputs = []string{
	"", ":", ":80", "1.2.3.4", "1.2.3.4:", "1.2.3.4:0", "1.2.3.4:80", "1.2.3.4:080",
	"1.2.3.4:65535", "1.2.3.4:65536", "1.2.3.4:+80", "1.2.3.4:-80", "1.2.3.4:8x",
	"1.2.3.4:1_0", "1.2.3.400:80", "[1.2.3.4]:80", "[::1]:80", "[::1]:", "[::1]",
	"[::1:80", "::1:80", "[]:80", "[::ffff:1.2.3.4]:80", "[::ffff:c000:0280]:65535",
	"[bad]:80", "[::gggg]:80", "[2001:db8::1]:443", "[::]:0", "0.0.0.0:0",
	"[[::1]]:80", "[::1]]:80", "1.2.3.4:80:80", "[::1]:80:80", "a:80",
	// Valid in Go, but with a zone.
	"[fe80::1%eth0]:80",
}

func addrPortRows() []string {
	var rows []string
	for _, in := range addrPortInputs {
		p, err := netip.ParseAddrPort(in)
		if err != nil || p.Addr().Zone() != "" {
			rows = append(rows, fmt.Sprintf("{.in = %s, .ok = false},", cstr(in)))
			continue
		}
		rows = append(rows, fmt.Sprintf("{%s, true, %s},", cstr(in), cstr(p.String())))
	}
	return rows
}

var prefixInputs = []string{
	"", "/", "1.2.3.0", "1.2.3.0/", "1.2.3.0/0", "1.2.3.0/24", "1.2.3.4/24",
	"1.2.3.0/32", "1.2.3.0/33", "1.2.3.0/033", "1.2.3.0/+24", "1.2.3.0/-1",
	"1.2.3.0/00", "1.2.3.0/ 24", "1.2.3.0/24 ", "0.0.0.0/0", "255.255.255.255/32",
	"100.64.0.0/10", "10.1.2.3/8", "172.16.5.4/12", "::/0", "::1/128", "2001:db8::/32",
	"2001:db8::1/32", "2000::/3", "2001:db8::/129", "::ffff:1.2.3.4/120",
	"::ffff:1.2.3.4/24", "::ffff:1.2.3.4/128", "1.2.3.0/24/24", "fe80::1%eth0/64",
	"1.2.3.4/99999999999999999999", "ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff/127",
	"2001:db8:85a3::8a2e:370:7334/64", "2001:db8::/1", "/24",
}

func prefixRows() []string {
	var rows []string
	for _, in := range prefixInputs {
		p, err := netip.ParsePrefix(in)
		if err != nil {
			rows = append(rows, fmt.Sprintf("{.in = %s, .ok = false},", cstr(in)))
			continue
		}
		rows = append(rows, fmt.Sprintf("{%s, true, %s, %d, %s, %t},",
			cstr(in), cstr(p.String()), p.Bits(), cstr(p.Masked().String()), p.IsSingleIP()))
	}
	return rows
}

var pairPrefixes = []string{
	"0.0.0.0/0", "1.0.0.0/8", "1.2.0.0/16", "1.2.3.0/24", "1.2.3.4/24", "1.2.3.4/32",
	"1.2.3.5/32", "2.0.0.0/8", "::/0", "::ffff:0:0/96", "::ffff:1.2.3.0/120",
	"2001:db8::/32", "2001:db8:1::/48", "2001:db9::/32", "::1/128",
}

var containsAddrs = []string{
	"", "0.0.0.0", "1.2.3.4", "1.2.3.255", "1.2.4.1", "1.3.0.0", "2.0.0.1", "255.255.255.255",
	"::", "::1", "::ffff:1.2.3.4", "2001:db8::1", "2001:db8:1::1", "2001:db9::1",
}

func containsRows() []string {
	var rows []string
	for _, ps := range pairPrefixes {
		p := netip.MustParsePrefix(ps)
		for _, a := range containsAddrs {
			rows = append(rows, fmt.Sprintf("{%s, %s, %t},", cstr(ps), cstr(a), p.Contains(parse(a))))
		}
	}
	return rows
}

func pairRows() []string {
	var rows []string
	for _, ps := range pairPrefixes {
		p := netip.MustParsePrefix(ps)
		for _, os := range pairPrefixes {
			o := netip.MustParsePrefix(os)
			rows = append(rows, fmt.Sprintf("{%s, %s, %t, %d},", cstr(ps), cstr(os), p.Overlaps(o), p.Compare(o)))
		}
	}
	return rows
}

func write(dir, name string, rows []string) {
	head := "// Code generated by gen/netip from Go's net/netip. DO NOT EDIT.\n"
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
	write(dir, "addr.inc", addrRows())
	write(dir, "addr_compare.inc", compareRows())
	write(dir, "addr_prefix.inc", addrPrefixRows())
	write(dir, "addr_port.inc", addrPortRows())
	write(dir, "prefix.inc", prefixRows())
	write(dir, "prefix_contains.inc", containsRows())
	write(dir, "prefix_pairs.inc", pairRows())
}
