// Output for a wasm32-freestanding test build run under a WASI runtime.
#include "so/builtin/builtin.h"

typedef struct {
    const so_byte* buf;
    uint32_t len;
} ciovec;

__attribute__((import_module("wasi_snapshot_preview1"), import_name("fd_write")))
int32_t
wasi_fd_write(int32_t fd, const ciovec* iovs, int32_t iovs_len, uint32_t* nwritten);

so_int so_write_out(const so_byte* buf, so_int len) {
    ciovec iov = {buf, (uint32_t)len};
    uint32_t n = 0;
    wasi_fd_write(1, &iov, 1, &n);
    return (so_int)n;
}
