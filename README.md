# ☀️ Solod: Batteries for C

Solod is a batteries-included C11 library inspired by Go's stdlib.

Highlights:

- Includes packages for bytes, hash maps, UTF-8, time, random numbers, JSON, networking, and more.
- Explicit memory management with Zig-style allocators, designed to keep heap allocations minimal (often zero).
- Builds for Linux, macOS, Windows, WebAssembly, and freestanding targets.
- Readable code with minimal macro magic.

Solod is for C programmers who are not satisfied with libc or GLib, but would rather not switch to another language.

[Example](#example) •
[Documentation](#documentation) •
[Installation](#installation) •
[Compatibility](#compatibility) •
[Contributing](#contributing)

> Solod was previously a subset of Go that transpiled to C. Eventually, I realized that supporting Go syntax added little value and mostly introduced semantic pitfalls and C bindings overhead — so I pivoted the project to a plain C library. The old code is in the [legacy](https://github.com/solod-dev/solod/tree/legacy) branch.

## Example

A sorted word frequency counter backed by a stack arena:

```c
#include "so/fmt/fmt.h"
#include "so/maps/maps.h"
#include "so/mem/mem.h"
#include "so/slices/slices.h"
#include "so/strings/strings.h"

// Define a map[string]int type.
maps_define(word_counts, so_string, so_int);

int main(void) {
    // Allocate everything from a stack buffer.
    so_byte buf[4096];
    mem_arena arena = mem_new_arena(so_make_slice(so_bytes, buf));
    mem_allocator a = mem_arena_as_allocator(&arena);

    // Split text by whitespace (zero-copy) and count word occurrences.
    so_string text = so_str("to be or not to be\n is not a be");
    word_counts counts = maps_new(word_counts, &a, 0);
    strings_iter sit = strings_fields(text);
    so_string word = {0};
    while (strings_iter_next(&sit, &word)) {
        so_int count = maps_get(&counts, word);
        maps_set(&counts, word, count + 1);
    }

    // Collect words into a slice and sort them alphabetically.
    so_strings words = {0};
    maps_iter mit = maps_range(&counts);
    while (maps_iter_next(&mit)) {
        word = maps_iter_key(&counts, &mit);
        words = slices_append(&a, words, word);
    }
    slices_sort(words);  // in-place

    // Print the word counts.
    for (so_int i = 0; i < words.len; i++) {
        word = so_at(words, i);
        so_int count = maps_get(&counts, word);
        fmt_printf("%-4s %d\n", fmt_str(word), fmt_int(count));
    }
}
```

## Documentation

Start with the library [concepts](doc/concepts.md). The rest of the library is split into domain packages inspired by or ported from Go. See their headers for documentation.

Alternatively, check out [Solod by example](https://github.com/solod-dev/example) for small, practical programs that solve common tasks with Solod.

Solod is pre-1.0, so package APIs may change.

| Package | Description | Size (approx.) |
|-|-|-:|
| [binary](so/binary/binary.h) | Big-endian and little-endian integer encoding | 100 LOC |
| [bits](so/bits/bits.h) | Bit counting and manipulation for unsigned integers | 300 LOC |
| [bufio](so/bufio/bufio.h) | Buffered I/O (reader, writer, and scanner) | 750 LOC |
| [builtin](so/builtin/builtin.h) | Core types and operations: strings, slices, errors, panics | 200 LOC |
| [bytes](so/bytes/bytes.h) | Byte slice manipulation, buffer, and reader | 400 LOC |
| [cmp](so/cmp/cmp.h) | Generic comparisons for ordered types | 100 LOC |
| [crand](so/crand/crand.h) | Cryptographically secure random bytes | 100 LOC |
| [filepath](so/filepath/filepath.h) | OS-native filename path manipulation | 500 LOC |
| [flag](so/flag/flag.h) | Command-line flag parsing | 300 LOC |
| [fmt](so/fmt/fmt.h) | Go-style formatted output | 950 LOC |
| [hash](so/hash/hash.h) | Digest algorithm interface | 50 LOC |
| [hex](so/hex/hex.h) | Hexadecimal encoding and decoding | 100 LOC |
| [hmac](so/hmac/hmac.h) | Keyed-Hash Message Authentication Code (HMAC) | 100 LOC |
| [io](so/io/io.h) | Basic I/O interfaces (`io_reader`, `io_writer`) and helpers | 150 LOC |
| [json](so/json/json.h) | Streaming RFC 8259 JSON decoder and encoder | 1,300 LOC |
| [maps](so/maps/maps.h) | Typed, allocator-backed hash maps | 650 LOC |
| [mem](so/mem/mem.h) | Allocator interface, system allocator, arena, and tracker | 300 LOC |
| [net](so/net/net.h) | TCP, UDP, and Unix domain socket networking | 1,300 LOC |
| [netip](so/netip/netip.h) | IP address, address-port, and prefix value types | 500 LOC |
| [os](so/os/os.h) | Files, directories, environment variables, and process helpers | 1,000 LOC |
| [path](so/path/path.h) | Slash-separated path manipulation | 100 LOC |
| [rand](so/rand/rand.h) | Pseudo-random number generators (PCG) | 600 LOC |
| [sha256](so/sha256/sha256.h) | SHA-256 hash algorithm | 200 LOC |
| [sha512](so/sha512/sha512.h) | SHA-384 and SHA-512 hash algorithms | 250 LOC |
| [slices](so/slices/slices.h) | Generic slice operations: append, search, clone, min/max, sort | 600 LOC |
| [slog](so/slog/slog.h) | Structured logging with levels and key-value attributes | 350 LOC |
| [strconv](so/strconv/strconv.h) | Conversions between strings and numbers/booleans, quoting | 1,500 LOC |
| [strings](so/strings/strings.h) | UTF-8 string manipulation, iterators, builder, and reader | 1,000 LOC |
| [sync](so/sync/sync.h) | Mutexes, condvars, once, wait groups, threads, and typed channels | 800 LOC |
| [testing](so/testing/testing.h) | Unit testing and benchmarking harness | 700 LOC |
| [time](so/time/time.h) | Clocks, durations, dates, formatting, and parsing | 1,100 LOC |
| [unicode](so/unicode/unicode.h) | Unicode code point predicates and case mappings | 200 LOC |
| [utf8](so/utf8/utf8.h) | UTF-8 rune encoding, decoding, and validation | 300 LOC |
| [uuid](so/uuid/uuid.h) | UUID v4 and v7 generation, parsing, and formatting (RFC 9562) | 150 LOC |
| **Total** | **34 packages** | **17,000 LOC** |

> Package sizes count non-blank, non-comment C and header lines (`scc`), excluding tests, benchmarks, and generated lookup tables (`*.inc`).

## Installation

Download the release tarball (`solod-X.Y.Z.tar.gz`) and extract its `so/` directory into your project root or `vendor/` directory:

```sh
tar -xzf solod-X.Y.Z.tar.gz --strip-components=1 solod-X.Y.Z/so
```

Include Solod headers and sources when building your program:

```sh
cc -std=gnu11 -O2 -I. main.c so/*/*.c -o app
```

The release tarball omits tests and benchmarks, so `so/*/*.c` compiles cleanly as-is. If you are building from a git clone instead, exclude `*_test.c` and `*_bench.c`. You can also compile only the packages you use and their dependencies.

Platform and build notes:

- Windows (MinGW / `zig cc --target=x86_64-windows-gnu`): link `-lbcrypt -lws2_32`.
- Linux (glibc < 2.34): add `-pthread` when using `sync`.
- Freestanding builds: compile with `-nostdlib` (and optionally `-DSO_HEAP_SIZE=<bytes>` for `mem_system`'s static heap). Hosted-only packages (`os`, `net`, `sync`) compile to empty translation units when `__STDC_HOSTED__ == 0`.

In release builds, add `-DSO_NO_ASSERT` to disable API contract checks (`so_assert`), and `-flto` to inline across packages.

## Compatibility

Solod is GNU11 — C11 with several GCC/Clang extensions:

- Statement expressions (`({...})`) in macros.
- Compiler builtins (`__builtin_types_compatible_p`, `__builtin_unreachable`, bit-manipulation builtins).
- `__auto_type` and `__typeof__` for type inference in generic macros.
- `__attribute__((weak))` for freestanding hooks.

Supported compilers: GCC, Clang, and `zig cc`. MSVC is not supported.

Supported operating systems: Linux, BSDs, macOS, and Windows.

Supported platforms: amd64, arm64, riscv64, i386, and wasm32.

Solod can also target freestanding environments.

## Contributing

If there's a feature you need that's missing, please open an issue to discuss it. Only open issues for real use cases you actually have, not for hypothetical situations or features that would just be nice to have.

If you find a bug, open an issue or send a PR. Please don't send PRs with new features — open an issue instead.

## License

Go stdlib code by the [Go Authors](https://github.com/golang/go).

Solod code by [Anton Zhiyanov](https://antonz.org/).

Released under the BSD 3-Clause License.
