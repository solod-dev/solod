// Output, clock and entropy for a wasm32-freestanding test build run under a WASI runtime.
#include "so/builtin/builtin.h"
#include "so/crand/crand.h"
#include "so/time/time.h"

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

// --- Clock ---

#define wasi_clock_realtime 0
#define wasi_clock_monotonic 1

__attribute__((import_module("wasi_snapshot_preview1"), import_name("clock_time_get")))
int32_t
wasi_clock_time_get(uint32_t id, uint64_t precision, uint64_t* time);

typedef struct {
    uint64_t userdata;
    uint8_t tag;  // 0 = clock
    struct {
        uint32_t id;
        uint64_t timeout;
        uint64_t precision;
        uint16_t flags;  // 0 = relative timeout
    } clock;
} subscription;
_Static_assert(sizeof(subscription) == 48, "WASI subscription layout");

typedef struct {
    uint64_t userdata;
    uint16_t error;
    uint8_t type;
    struct {
        uint64_t nbytes;
        uint16_t flags;
    } fd_readwrite;
} event;
_Static_assert(sizeof(event) == 32, "WASI event layout");

__attribute__((import_module("wasi_snapshot_preview1"), import_name("poll_oneoff")))
int32_t
wasi_poll_oneoff(const subscription* in, event* out, uint32_t nsubscriptions, uint32_t* nevents);

void so_time_wall(int64_t* sec, int32_t* nsec) {
    uint64_t t = 0;
    wasi_clock_time_get(wasi_clock_realtime, 1, &t);
    *sec = (int64_t)(t / 1000000000);
    *nsec = (int32_t)(t % 1000000000);
}

int64_t so_time_mono(void) {
    uint64_t t = 0;
    wasi_clock_time_get(wasi_clock_monotonic, 1, &t);
    return (int64_t)t + 1;  // never 0
}

void so_time_sleep(int64_t ns) {
    subscription sub = {.tag = 0, .clock = {.id = wasi_clock_monotonic, .timeout = (uint64_t)ns}};
    event ev;
    uint32_t n = 0;
    wasi_poll_oneoff(&sub, &ev, 1, &n);
}

// --- Entropy ---

__attribute__((import_module("wasi_snapshot_preview1"), import_name("random_get")))
int32_t
wasi_random_get(so_byte* buf, uint32_t len);

so_int so_crand_read(so_byte* buf, so_int size) {
    return wasi_random_get(buf, (uint32_t)size) == 0 ? size : 0;
}
