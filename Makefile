# Usage: make test [mode=default|fast|gcc|bare|i386|riscv64|windows] [run=Filter] [v=1]
#        make bench [run=Filter] [n=Iterations]  (make bench > doc/benchmarks.txt
#                                                  to update the baseline)
#        make dist [version=X.Y.Z] | loc [pkg=Name] | vectors | fmt

mode ?= default
heap ?= 4194304

SRC := $(filter-out %_test.c %_bench.c,$(wildcard so/*/*.c))
TESTS := $(wildcard so/*/*_test.c) so/main_test.c
BENCHES := $(wildcard so/*/*_bench.c) so/main_bench.c
OUT := build/$(mode)

CFLAGS_CORE := -O2 -g -std=gnu11 -Wall -Wextra -Wshadow -Wconversion -Wmissing-prototypes -Werror -Wno-unused-parameter -I.
SANITIZE := -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
ARGS := $(if $(v),-v) $(run)

DOCKER_ALPINE = docker run --rm -v $(CURDIR):/src -w /src --platform $(1) alpine:edge

ifeq ($(OS),Windows_NT)
  HOST_EXE := .exe
  HOST_LDLIBS := -lbcrypt -lws2_32
endif

ifeq ($(mode),default)
  CC := cc
  CFLAGS := $(CFLAGS_CORE) $(SANITIZE)
  LDLIBS := $(HOST_LDLIBS)
  BIN := $(OUT)/test$(HOST_EXE)
  RUN := $(BIN) $(ARGS)
else ifeq ($(mode),fast)
  CC := cc
  CFLAGS := $(CFLAGS_CORE) -DSO_NO_ASSERT
  LDLIBS := $(HOST_LDLIBS)
  BIN := $(OUT)/test$(HOST_EXE)
  RUN := $(BIN) $(ARGS)
else ifeq ($(mode),gcc)
  CC := docker run --rm -v $(CURDIR):/src -w /src gcc:15.2.0 gcc
  CFLAGS := $(CFLAGS_CORE) $(SANITIZE)
  BIN := $(OUT)/test
  RUN := docker run --rm -v $(CURDIR):/src -w /src gcc:15.2.0 $(BIN) $(ARGS)
else ifeq ($(mode),bare)
  CC := zig cc --target=wasm32-freestanding
  CFLAGS := $(CFLAGS_CORE) -nostdlib -Wl,--no-entry -Wl,--export=main -DSO_HEAP_SIZE=$(heap)
  SRC += so/testing/bare/harness.c
  BIN := $(OUT)/test.wasm
  RUN := wasmtime --invoke main $(BIN) 0 0 2>/dev/null | tee /dev/stderr | tail -1 | grep -qx 0
else ifeq ($(mode),i386)
  CC := zig cc --target=x86-linux-musl
  CFLAGS := $(CFLAGS_CORE) -static
  BIN := $(OUT)/test
  RUN := $(call DOCKER_ALPINE,linux/386) $(BIN) $(ARGS)
else ifeq ($(mode),riscv64)
  CC := zig cc --target=riscv64-linux-musl
  CFLAGS := $(CFLAGS_CORE) -static
  BIN := $(OUT)/test
  RUN := $(call DOCKER_ALPINE,linux/riscv64) $(BIN) $(ARGS)
else ifeq ($(mode),windows)
  CC := zig cc --target=x86_64-windows-gnu
  CFLAGS := $(CFLAGS_CORE)
  LDLIBS := -lbcrypt -lws2_32
  BIN := $(OUT)/test.exe
  RUN := wine $(BIN) $(ARGS)
else
  $(error unknown mode: $(mode))
endif

.PHONY: test build bench loc vectors fmt dist clean

test: build
	$(RUN)

build:
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $(BIN) $(SRC) $(TESTS) $(LDLIBS)

# bench builds natively without sanitizers or asserts, like mode=fast, and
# with LTO so calls between packages can be inlined. It prints the setup
# before the results, so that saved output records what it was measured on.
BENCH_CFLAGS := $(CFLAGS_CORE) -flto -DSO_NO_ASSERT
BENCH_CPU := $(shell sysctl -n machdep.cpu.brand_string 2>/dev/null || \
	sed -n 's/^model name[[:space:]]*: //p' /proc/cpuinfo 2>/dev/null | head -1)

bench:
	@mkdir -p build/bench
	@cc $(BENCH_CFLAGS) -o build/bench/bench$(HOST_EXE) $(SRC) $(BENCHES) $(HOST_LDLIBS)
	@echo "cc: $$(cc --version | head -1)"
	@echo "cflags: $(BENCH_CFLAGS)"
	@echo "alloc: system malloc"
	@echo "cpu: $(BENCH_CPU)"
	@build/bench/bench$(HOST_EXE) $(if $(n),-n $(n)) $(run)

vectors: GO_FILEPATH_TEST = $(shell go env GOROOT)/src/path/filepath/path_test.go
vectors:
	cd gen && go run ./binary ../so/binary/testdata
	cd gen && go run ./bits ../so/bits/testdata
	cd gen && go run ./bytes ../so/bytes/testdata
	cd gen && go run ./cmp ../so/cmp/testdata
	cd gen && go run ./fmt ../so/fmt/testdata
	cd gen && go run ./flag ../so/flag/testdata
	cd gen && go run ./filepath $(GO_FILEPATH_TEST) ../so/filepath/testdata unix
	@# Windows vectors come from Go's Windows filepath, run under wine.
	@mkdir -p build
	cd gen && GOOS=windows GOARCH=amd64 go build -o ../build/gen-filepath.exe ./filepath
	wine build/gen-filepath.exe Z:$(GO_FILEPATH_TEST) Z:$(CURDIR)/so/filepath/testdata windows >/dev/null 2>&1
	cd gen && go run ./hex ../so/hex/testdata
	cd gen && go run ./hmac ../so/hmac/testdata
	cd gen && go run ./json ../so/json/testdata
	cd gen && go run ./mem ../so/mem/testdata
	cd gen && go run ./net ../so/net/testdata
	cd gen && go run ./netip ../so/netip/testdata
	cd gen && go run ./path ../so/path/testdata
	@# NormFloat64 and ExpFloat64 depend on the last bits of math.Exp and math.Log,
	@# so generate on wasm, which has no assembly versions or fused multiply-add.
	@mkdir -p build
	cd gen && GOOS=wasip1 GOARCH=wasm go build -o ../build/gen-rand.wasm ./rand
	wasmtime run --dir=$(CURDIR)/so/rand/testdata build/gen-rand.wasm $(CURDIR)/so/rand/testdata
	cd gen && go run ./sha256 ../so/sha256/testdata
	cd gen && go run ./sha512 ../so/sha512/testdata
	cd gen && go run ./slices ../so/slices/testdata
	cd gen && go run ./slog ../so/slog/testdata
	cd gen && go run ./strconv ../so/strconv
	cd gen && go run ./strings ../so/strings/testdata
	cd gen && go run ./time ../so/time/testdata
	cd gen && go run ./unicode ../so/unicode
	cd gen && go run ./utf8 ../so/utf8/testdata

fmt:
	clang-format -i $(wildcard so/*.c so/*/*.[ch] so/*/*/*.[ch])

LOC_FILES = $(filter-out %_test.c %_bench.c,$(wildcard so/$(if $(pkg),$(pkg),*)/*.[ch]))

loc:
	@test -n "$(LOC_FILES)" || { echo "unknown package: $(pkg)" >&2; exit 1; }
	@scc --no-cocomo --no-size $(LOC_FILES)

# dist packs the library sources and generated tables
# (without tests, benchmarks, test data, or test harnesses)
# into build/solod-$(version).tar.gz.
version ?= dev
DIST := solod-$(version)
DIST_FILES := $(filter-out %_test.c %_bench.c,$(wildcard so/*/*.[ch] so/*/*.inc)) LICENSE README.md

dist:
	rm -rf build/$(DIST) build/$(DIST).tar.gz
	@mkdir -p build/$(DIST)
	@for f in $(DIST_FILES); do mkdir -p build/$(DIST)/$$(dirname $$f) && cp $$f build/$(DIST)/$$f; done
	tar -czf build/$(DIST).tar.gz -C build $(DIST)
	@rm -rf build/$(DIST)
	@echo build/$(DIST).tar.gz

clean:
	rm -rf build
