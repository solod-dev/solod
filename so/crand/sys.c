// The entropy hook: hosted definitions of so_crand_read for POSIX and
// Windows, and a weak default for a freestanding target.

#include "so/crand/crand.h"

#if __STDC_HOSTED__ && defined(_WIN32)

// BCryptGenRandom requires linking the program with -lbcrypt.
#include <windows.h>
#include <bcrypt.h>

so_int so_crand_read(so_byte* buf, so_int size) {
    // BCryptGenRandom counts the bytes in 32 bits. A null algorithm handle
    // draws from the preferred generator of the system.
    for (so_int off = 0; off < size;) {
        ULONG n = size - off > 0x40000000 ? 0x40000000 : (ULONG)(size - off);
        if (BCryptGenRandom(NULL, buf + off, n, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
            so_panic("crand: BCryptGenRandom failed");
        }
        off += (so_int)n;
    }
    return size;
}

#elif __STDC_HOSTED__ && (defined(__APPLE__) || defined(__OpenBSD__) || defined(__NetBSD__))

#include <stdlib.h>

so_int so_crand_read(so_byte* buf, so_int size) {
    if (size <= 0) return 0;
    arc4random_buf(buf, (size_t)size);
    return size;
}

#elif __STDC_HOSTED__ && (defined(__linux__) || defined(__FreeBSD__) || defined(__DragonFly__))

#include <errno.h>
#include <sys/random.h>

so_int so_crand_read(so_byte* buf, so_int size) {
    for (so_int off = 0; off < size;) {
        // FreeBSD caps getrandom at INT_MAX; 1 GiB also avoids narrowing on 32-bit targets.
        size_t chunk = size - off > 0x40000000 ? 0x40000000 : (size_t)(size - off);
        ssize_t n = getrandom(buf + off, chunk, 0);
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            so_panic("crand: getrandom failed");
        }
        off += (so_int)n;
    }
    return size;
}

#elif __STDC_HOSTED__

#include <unistd.h>

so_int so_crand_read(so_byte* buf, so_int size) {
    // getentropy reads 256 bytes at most.
    for (so_int off = 0; off < size;) {
        size_t n = size - off < 256 ? (size_t)(size - off) : 256;
        if (getentropy(buf + off, n) != 0) {
            so_panic("crand: getentropy failed");
        }
        off += (so_int)n;
    }
    return size;
}

#else  // !__STDC_HOSTED__

// A freestanding target overrides this definition to provide entropy.

__attribute__((weak)) so_int so_crand_read(so_byte* buf, so_int size) {
    (void)buf;
    (void)size;
    return 0;
}

#endif
