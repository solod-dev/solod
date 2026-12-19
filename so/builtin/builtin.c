#include "so/builtin/builtin.h"

#if __STDC_HOSTED__
#include <stdio.h>
#include <stdlib.h>
#if defined(_WIN32)
#include <io.h>
#else
#include <errno.h>
#include <unistd.h>
#endif
#endif

// --- Output ---

#if __STDC_HOSTED__

// so_write_out writes straight to file descriptor 1, without buffering,
// so that it keeps its order with other writes to the descriptor (such as
// through os_stdout).
so_int so_write_out(const so_byte* buf, so_int len) {
    const so_int max_rw = 1 << 30;  // write at most 1GB at a time
    so_int total = 0;
    while (total < len) {
        so_int chunk = len - total < max_rw ? len - total : max_rw;
#if defined(_WIN32)
        int n = _write(1, buf + total, (unsigned)chunk);
#else
        ssize_t n = write(1, buf + total, (size_t)chunk);
        if (n < 0 && errno == EINTR) continue;
#endif
        if (n <= 0) break;
        total += n;
    }
    return total;
}

#else

// A freestanding target overrides this definition to make output visible.
__attribute__((weak)) so_int so_write_out(const so_byte* buf, so_int len) {
    (void)buf;
    return len;
}

#endif

// --- Panics ---

#if __STDC_HOSTED__

static void default_panic(const char* msg, const char* file, int line) {
    fflush(stdout);
    fprintf(stderr, "panic: %s\n  %s:%d\n", msg, file, line);
    abort();
}

#else

static void write_cstr(const char* s) {
    so_string str = so_make_string(s);
    so_write_out(str.data, str.len);
}

static void write_int(int n) {
    char buf[16];
    int i = sizeof(buf);
    unsigned u = n < 0 ? 0u - (unsigned)n : (unsigned)n;
    do {
        buf[--i] = (char)('0' + u % 10);
        u /= 10;
    } while (u > 0);
    if (n < 0) buf[--i] = '-';
    so_write_out((const so_byte*)buf + i, (so_int)sizeof(buf) - i);
}

static void default_panic(const char* msg, const char* file, int line) {
    write_cstr("panic: ");
    write_cstr(msg);
    write_cstr("\n  ");
    write_cstr(file);
    write_cstr(":");
    write_int(line);
    write_cstr("\n");
    __builtin_trap();
}

#endif  // __STDC_HOSTED__

static so_panic_handler panic_handler = default_panic;

so_panic_handler so_set_panic_handler(so_panic_handler h) {
    so_panic_handler prev = panic_handler;
    panic_handler = h ? h : default_panic;
    return prev;
}

_Noreturn void so_panic_at(const char* msg, const char* file, int line) {
    panic_handler(msg, file, line);
    // The handler must not return. If it does, stop anyway.
    __builtin_trap();
}
