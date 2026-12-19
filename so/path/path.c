// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/path/path.h"

static so_int last_slash(so_string p) {
    so_int i = p.len - 1;
    while (i >= 0 && p.data[i] != '/') i--;
    return i;
}

so_string path_clean(so_bytes buf, so_string p) {
    so_assert(buf.len >= p.len, "path_clean: buffer too short");
    if (p.len == 0) return so_str(".");

    // Invariants:
    //	reading from p; r is index of next byte to process.
    //	writing to out; w is index of next byte to write.
    //	dotdot is index in out where .. must stop, either because
    //		it is the leading slash or it is a leading ../../.. prefix.
    // The writes never overtake the reads (w <= r), so out may be p's
    // own bytes.
    const so_byte* in = p.data;
    so_byte* out = buf.data;
    so_int n = p.len;
    bool rooted = in[0] == '/';
    so_int r = 0, w = 0, dotdot = 0;
    if (rooted) {
        out[w++] = '/';
        r = dotdot = 1;
    }

    while (r < n) {
        if (in[r] == '/') {
            // empty path element
            r++;
        } else if (in[r] == '.' && (r + 1 == n || in[r + 1] == '/')) {
            // . element
            r++;
        } else if (in[r] == '.' && in[r + 1] == '.' && (r + 2 == n || in[r + 2] == '/')) {
            // .. element: remove to last /
            r += 2;
            if (w > dotdot) {
                // can backtrack
                w--;
                while (w > dotdot && out[w] != '/') w--;
            } else if (!rooted) {
                // cannot backtrack, but not rooted, so append .. element.
                if (w > 0) out[w++] = '/';
                out[w++] = '.';
                out[w++] = '.';
                dotdot = w;
            }
        } else {
            // real path element.
            // add slash if needed
            if ((rooted && w != 1) || (!rooted && w != 0)) out[w++] = '/';
            // copy element
            for (; r < n && in[r] != '/'; r++) out[w++] = in[r];
        }
    }

    // Turn empty string into "."
    if (w == 0) out[w++] = '.';
    return (so_string){out, w};
}

void path_split(so_string p, so_string* dir, so_string* file) {
    so_int i = last_slash(p);
    if (dir != NULL) *dir = (so_string){p.data, i + 1};
    if (file != NULL) *file = (so_string){p.data + i + 1, p.len - i - 1};
}

so_string path_join(mem_allocator* a, so_strings elems) {
    so_int size = 0;
    for (so_int i = 0; i < elems.len; i++) {
        if (elems.data[i].len > PTRDIFF_MAX - size) so_panic("path_join: output length overflow");
        size += elems.data[i].len;
    }
    if (size == 0) return (so_string){mem_alloc(a, 0, 1), 0};
    if (elems.len - 1 > PTRDIFF_MAX - size) so_panic("path_join: output length overflow");
    so_int cap = size + elems.len - 1;

    so_byte* data = mem_alloc(a, cap, 1);
    so_int n = 0;
    for (so_int i = 0; i < elems.len; i++) {
        so_string e = elems.data[i];
        if (e.len == 0) continue;
        if (n > 0) data[n++] = '/';
        memcpy(data + n, e.data, (size_t)e.len);
        n += e.len;
    }
    // Clean in place, then shrink to the exact length,
    // which is the size mem_delete_string frees.
    so_string p = path_clean((so_bytes){data, n, cap}, (so_string){data, n});
    data = mem_realloc(a, data, cap, p.len, 1);
    return (so_string){data, p.len};
}

so_string path_ext(so_string p) {
    for (so_int i = p.len - 1; i >= 0 && p.data[i] != '/'; i--) {
        if (p.data[i] == '.') return (so_string){p.data + i, p.len - i};
    }
    return (so_string){0};
}

so_string path_base(so_string p) {
    if (p.len == 0) return so_str(".");
    // Strip trailing slashes.
    while (p.len > 0 && p.data[p.len - 1] == '/') p.len--;
    // Find the last element
    so_int i = last_slash(p);
    if (i >= 0) p = (so_string){p.data + i + 1, p.len - i - 1};
    // If empty now, it had only slashes.
    if (p.len == 0) return so_str("/");
    return p;
}

so_string path_dir(so_bytes buf, so_string p) {
    so_assert(buf.len >= p.len, "path_dir: buffer too short");
    so_string dir;
    path_split(p, &dir, NULL);
    if (dir.len == 0 && p.len > 0) {
        // Keep the result in buf, as path_clean does for a non-empty path.
        buf.data[0] = '.';
        return (so_string){buf.data, 1};
    }
    return path_clean(buf, dir);
}
