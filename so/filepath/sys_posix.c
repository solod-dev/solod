// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// POSIX (and freestanding) parts of the filepath package.
#if !defined(_WIN32)

#include "so/filepath/filepath.h"
#include "so/filepath/sys.h"

so_int filepath__volume_len(so_string p) {
    return 0;
}

so_int filepath__post_clean(so_byte* out, so_int w, so_int end, so_int vol, bool changed) {
    return w;
}

bool filepath_is_abs(so_string p) {
    return p.len > 0 && p.data[0] == '/';
}

so_int filepath__join(so_byte* out, so_strings elems) {
    // Join from the first non-empty element on.
    so_int i = 0;
    while (i < elems.len && elems.data[i].len == 0) i++;
    so_int n = 0;
    for (; i < elems.len; i++) {
        so_string e = elems.data[i];
        if (n > 0) out[n++] = '/';
        memcpy(out + n, e.data, (size_t)e.len);
        n += e.len;
    }
    return n;
}

bool filepath__same_word(so_string a, so_string b) {
    return a.len == b.len && memcmp(a.data, b.data, (size_t)a.len) == 0;
}

#if __STDC_HOSTED__

#include "so/os/os.h"

so_error* filepath_abs(mem_allocator* a, so_string p, so_string* abs) {
    // An absolute path only needs cleaning, which joining one element does.
    so_byte buf[os_max_path_len];
    so_string elems[2];
    so_int n = 0;
    if (!filepath_is_abs(p)) {
        so_error* err = os_getwd(so_make_slice(so_bytes, buf), &elems[n++]);
        if (err != NULL) return err;
    }
    elems[n++] = p;
    so_string s = filepath_join(a, (so_strings){elems, n, n});
    if (abs != NULL) {
        *abs = s;
    } else {
        mem_delete_string(a, s);
    }
    return NULL;
}

#endif  // __STDC_HOSTED__

#endif  // !_WIN32
