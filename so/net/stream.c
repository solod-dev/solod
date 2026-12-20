// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Reads, writes, accepts and connects on stream sockets, shared by TCP and
// Unix sockets.

#if __STDC_HOSTED__

#include "so/net/net.h"
#include "so/net/sys.h"

so_error* net__read(intptr_t s, so_bytes p, so_int* n, time_time t) {
    if (p.len == 0) return NULL;
    so_int len = p.len < net__max_rw ? p.len : net__max_rw;
    for (;;) {
        // An expired deadline fails even if data is waiting, as in Go.
        if (net__expired(t)) return &net_err_timeout;
        so_error* err = net__sys_recv(s, p.data, len, n);
        if (err == NULL) return *n == 0 ? &io_eof : NULL;
        if (err != &net__err_would_block) return err;
        err = net__wait(s, false, t);
        if (err != NULL && err != &net__err_would_block) return err;
    }
}

so_error* net__write(intptr_t s, so_bytes p, so_int* n, time_time t) {
    // A send may write fewer bytes than asked when the socket's send
    // buffer fills up, so keep writing until all of p is written.
    while (*n < p.len) {
        if (net__expired(t)) return &net_err_timeout;
        so_int len = p.len - *n < net__max_rw ? p.len - *n : net__max_rw;
        so_int nw = 0;
        so_error* err = net__sys_send(s, p.data + *n, len, &nw);
        if (err == &net__err_would_block) {
            err = net__wait(s, true, t);
            if (err != NULL && err != &net__err_would_block) return err;
            continue;
        }
        if (err != NULL) return err;
        if (nw == 0) return &io_err_short_write;
        *n += nw;
    }
    return NULL;
}

so_error* net__accept(intptr_t s, time_time t, intptr_t* c, netip_addr_port* raddr) {
    for (;;) {
        if (net__expired(t)) return &net_err_timeout;
        so_error* err = net__sys_accept(s, c, raddr);
        if (err != &net__err_would_block) return err;
        err = net__wait(s, false, t);
        if (err != NULL && err != &net__err_would_block) return err;
    }
}

so_error* net__connect(intptr_t s, so_error* err, time_time t) {
    while (err == &net__err_would_block) {
        if (net__expired(t)) return &net_err_timeout;
        err = net__wait(s, true, t);
        if (err == NULL) err = net__sys_connect_result(s);
    }
    return err;
}

#endif  // __STDC_HOSTED__
