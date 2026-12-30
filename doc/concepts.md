# Concepts

Most of the design decisions are obvious from the code. This document explains the rest.

## Compatibility

The library is gnu11: C11 with common extensions and builtins supported by both Clang and GCC.

Packages support freestanding mode when possible, using the `__STDC_HOSTED__` check to provide fallback implementations or hooks. See `so/mem/mem.c` for an example.

## Naming

The library almost always uses snake case. The only exception is configuration macros, which use all caps (`SO_NO_ASSERT`).

Common naming patterns:

- `package_function` (`strings_last_index`).
- `package_type` (`bytes_buffer`).
- `package_type_method` (`bytes_buffer_read_byte`).
- `package_variable` (`io_eof`).
- `package_constant` (`io_seek_start`).

The type part in the method name is often omitted for a package's main type (`rand_intn` instead of `rand_rand_intn`) if it doesn't lead to name collisions.

Built-ins (`so/builtin/builtin.h`) use `so` as name prefix: `so_string`, `so_append`, etc. Other packages use their own package name as the prefix.

## Built-in types

The library uses a signed, pointer-sized integer (`so_int`) wherever Go uses `int` (including lengths and indices). Where Go uses a fixed-width type, the library uses the matching `<stdint.h>` type. There is also `so_uint` (an alias for `size_t`), `so_byte` (`uint8_t`), and `so_rune` (`int32_t`).

The library defines two composite built-in types: `so_string` (a read-only view) and `so_bytes` (a byte slice):

```c
// builtin.h
typedef struct { const so_byte* data; so_int len; } so_string;
typedef struct { so_byte* data; so_int len; so_int cap; } so_bytes;
```

There is also a `so_define_slice` macro for creating custom slice types:

```c
so_define_slice(i32s, int32_t);

int32_t arr[16];
i32s nums1 = so_make_slice(i32s, arr);  // len = cap = 16
i32s nums2 = {arr, 0, so_countof(arr)}; // len = 0, cap = 16
```

The library does not distinguish between nil and empty slices. To check if a slice is empty, callers use `len == 0`, not `data` or `cap`.

## Errors

An error is a sentinel value that wraps a string literal:

```c
// builtin.h
typedef const struct { const char* msg; } so_error;
```

Errors are only defined at package level, not inside functions. Errors are compared by identity, not by value:

```c
// io.h
extern so_error io_eof;
// io.c
so_error io_eof = errors_new("EOF");

// main.c
so_error* err = io_reader_read(r, buf, &n);
if (err == &io_eof) { ... }
```

## Interfaces

An interface is a struct of `self` plus method pointers:

```c
typedef struct {
    void* self;
    so_error* (*read)(void* self, so_bytes p, so_int* n);
} io_reader;
```

To wrap a concrete value in an interface, callers use an "as" helper:

```c
strings_reader r = strings_new_reader(so_str("hello"));
io_reader ir = strings_reader_as_reader(&r);
```

Callers invoke an interface method through a wrapper function named after the method:

```c
// Calls io_reader.read.
so_error* err = io_reader_read(ir, b, &n);
```

Interfaces are passed by value.

## Panics and asserts

The `so_panic(msg)` builtin calls a replaceable noreturn handler (`so_set_panic_handler`). By default, it prints the message with file and line, then calls `abort()`.

The `so_assert(cond, msg)` builtin is for contract checks at API boundaries. Define `SO_NO_ASSERT` to make it a no-op.

## Memory allocation

The library uses manual memory management with Zig-style explicit allocators. The allocator interface is defined in the `mem` package. Functions and types that allocate always take an allocator as the first parameter:

```c
// The returned string is allocated; the caller owns it.
so_string strings_clone(mem_allocator* a, so_string s);

// The buffer uses the allocator provided in the constructor.
typedef struct {
    mem_allocator* a;
    // ...
} bytes_buffer;
bytes_buffer bytes_new_buffer(mem_allocator* a);
void bytes_buffer_free(bytes_buffer* b);
```

The system allocator is available as `mem_system`.

Allocation functions panic on out-of-memory through the panic hook.

Built-in macros and functions like `so_append` never allocate. They panic when the slice is out of capacity.
