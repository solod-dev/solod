// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/filepath/filepath.h"
#include "so/filepath/sys.h"

so_error filepath_err_rel = errors_new("can't make path relative");

static const so_byte separator = filepath_separator;

// replace_byte replaces each old byte in s with new.
static void replace_byte(so_byte* s, so_int n, so_byte old, so_byte new) {
    for (so_int i = 0; i < n; i++) {
        if (s[i] == old) s[i] = new;
    }
}

// A cleanbuf is the output of cleaning, which may be written over the input:
// out may be in. Until the output differs from the input, the writes leave
// in as is. changed tells whether the output differs from the input, and
// end is the end of all bytes written, including those backtracked over.
typedef struct {
    const so_byte* in;
    so_byte* out;
    so_int w, end;
    bool changed;
} cleanbuf;

// append writes c to b. It requires b->w < the input length.
static void cleanbuf_append(cleanbuf* b, so_byte c) {
    if (b->in[b->w] != c) b->changed = true;
    b->out[b->w++] = c;
    if (b->w > b->end) b->end = b->w;
}

// clean_into cleans p into out, which has room for p.len + 2 bytes
// and may be p's own bytes, and returns the length.
static so_int clean_into(so_byte* out, so_string p) {
    so_int vol = filepath__volume_len(p);
    memmove(out, p.data, (size_t)vol);
    const so_byte* in = p.data + vol;
    so_int n = p.len - vol;
    if (n == 0) {
        if (vol > 1 && filepath_is_separator(p.data[0]) && filepath_is_separator(p.data[1])) {
            // should be UNC
            replace_byte(out, vol, '/', filepath_separator);
            return vol;
        }
        out[vol] = '.';
        return vol + 1;
    }
    bool rooted = filepath_is_separator(in[0]);

    // Invariants:
    //	reading from in; r is index of next byte to process.
    //	writing to buf; w is index of next byte to write.
    //	dotdot is index in buf where .. must stop, either because
    //		it is the leading slash or it is a leading ../../.. prefix.
    // The writes never overtake the reads (w <= r), so out may be in.
    cleanbuf b = {in, out + vol, 0, 0, false};
    so_int r = 0, dotdot = 0;
    if (rooted) {
        cleanbuf_append(&b, filepath_separator);
        r = dotdot = 1;
    }
    while (r < n) {
        if (filepath_is_separator(in[r])) {
            // empty path element
            r++;
        } else if (in[r] == '.' && (r + 1 == n || filepath_is_separator(in[r + 1]))) {
            // . element
            r++;
        } else if (in[r] == '.' && in[r + 1] == '.' && (r + 2 == n || filepath_is_separator(in[r + 2]))) {
            // .. element: remove to last separator
            r += 2;
            if (b.w > dotdot) {
                // can backtrack
                b.w--;
                while (b.w > dotdot && !filepath_is_separator(b.out[b.w])) b.w--;
            } else if (!rooted) {
                // cannot backtrack, but not rooted, so append .. element.
                if (b.w > 0) cleanbuf_append(&b, filepath_separator);
                cleanbuf_append(&b, '.');
                cleanbuf_append(&b, '.');
                dotdot = b.w;
            }
        } else {
            // real path element.
            // add slash if needed
            if ((rooted && b.w != 1) || (!rooted && b.w != 0)) cleanbuf_append(&b, filepath_separator);
            // copy element
            for (; r < n && !filepath_is_separator(in[r]); r++) cleanbuf_append(&b, in[r]);
        }
    }

    // Turn empty string into "."
    if (b.w == 0) cleanbuf_append(&b, '.');

    // avoid creating absolute paths on Windows
    so_int w = filepath__post_clean(b.out, b.w, b.end, vol, b.changed);
    replace_byte(out, vol + w, '/', filepath_separator);
    return vol + w;
}

so_string filepath_clean(so_bytes buf, so_string p) {
    so_assert(buf.len - 2 >= p.len, "filepath_clean: buffer too short");
    return (so_string){buf.data, clean_into(buf.data, p)};
}

so_string filepath_to_slash(so_bytes buf, so_string p) {
    so_assert(buf.len >= p.len, "filepath_to_slash: buffer too short");
    memmove(buf.data, p.data, (size_t)p.len);
    if (filepath_separator != '/') replace_byte(buf.data, p.len, filepath_separator, '/');
    return (so_string){buf.data, p.len};
}

so_string filepath_from_slash(so_bytes buf, so_string p) {
    so_assert(buf.len >= p.len, "filepath_from_slash: buffer too short");
    memmove(buf.data, p.data, (size_t)p.len);
    replace_byte(buf.data, p.len, '/', filepath_separator);
    return (so_string){buf.data, p.len};
}

// last_separator returns the index of the last separator in p at or after
// index lo, or lo - 1 if there is none.
static so_int last_separator(so_string p, so_int lo) {
    so_int i = p.len - 1;
    while (i >= lo && !filepath_is_separator(p.data[i])) i--;
    return i;
}

void filepath_split(so_string p, so_string* dir, so_string* file) {
    so_int i = last_separator(p, filepath__volume_len(p));
    if (dir != NULL) *dir = (so_string){p.data, i + 1};
    if (file != NULL) *file = (so_string){p.data + i + 1, p.len - i - 1};
}

// shrink frees the unused tail of the cap-byte block at data, which holds
// a string of n bytes, so that mem_delete_string frees the right size.
static so_string shrink(mem_allocator* a, so_byte* data, so_int cap, so_int n) {
    return (so_string){mem_realloc(a, data, cap, n, 1), n};
}

so_string filepath_join(mem_allocator* a, so_strings elems) {
    so_int size = 0;
    for (so_int i = 0; i < elems.len; i++) {
        if (elems.data[i].len > PTRDIFF_MAX - size) so_panic("filepath_join: output length overflow");
        size += elems.data[i].len;
    }
    if (size == 0) return (so_string){mem_alloc(a, 0, 1), 0};
    // Separators, a Windows `.\` prefix and the room cleaning needs.
    if (elems.len + 3 > PTRDIFF_MAX - size) so_panic("filepath_join: output length overflow");
    so_int cap = size + elems.len + 3;
    so_byte* data = mem_alloc(a, cap, 1);
    so_int n = filepath__join(data, elems);
    n = clean_into(data, (so_string){data, n});
    return shrink(a, data, cap, n);
}

so_string filepath_ext(so_string p) {
    for (so_int i = p.len - 1; i >= 0 && !filepath_is_separator(p.data[i]); i--) {
        if (p.data[i] == '.') return (so_string){p.data + i, p.len - i};
    }
    return (so_string){0};
}

// clean_alloc returns the cleaned p in a block of p.len + 2 bytes from a,
// which the caller frees with mem_delete_string after shrinking or with
// mem_free.
static so_string clean_alloc(mem_allocator* a, so_string p) {
    if (p.len > PTRDIFF_MAX - 2) so_panic("filepath: path too long");
    so_byte* data = mem_alloc(a, p.len + 2, 1);
    return (so_string){data, clean_into(data, p)};
}

static so_string copy_alloc(mem_allocator* a, so_string s) {
    so_byte* data = mem_alloc(a, s.len, 1);
    memcpy(data, s.data, (size_t)s.len);
    return (so_string){data, s.len};
}

static bool str_eq(so_string a, so_string b) {
    return a.len == b.len && memcmp(a.data, b.data, (size_t)a.len) == 0;
}

// rel computes the relative path from the cleaned base to the cleaned targ.
static so_error* rel(mem_allocator* a, so_string base, so_string targ, so_string base_vol, so_string targ_vol,
                     so_string* out) {
    if (filepath__same_word(targ, base)) {
        *out = copy_alloc(a, so_str("."));
        return NULL;
    }
    base = (so_string){base.data + base_vol.len, base.len - base_vol.len};
    targ = (so_string){targ.data + targ_vol.len, targ.len - targ_vol.len};
    if (str_eq(base, so_str("."))) {
        base.len = 0;
    } else if (base.len == 0 && base_vol.len > 2 /* isUNC */) {
        // Treat any targetpath matching `\\host\share` basePath as absolute path.
        base = (so_string){&separator, 1};
    }

    // Can't use filepath_is_abs - `\a` and `a` are both relative in Windows.
    bool base_slashed = base.len > 0 && base.data[0] == filepath_separator;
    bool targ_slashed = targ.len > 0 && targ.data[0] == filepath_separator;
    if (base_slashed != targ_slashed || !filepath__same_word(base_vol, targ_vol)) return &filepath_err_rel;

    // Position base[b0:bi] and targ[t0:ti] at the first differing elements.
    so_int bl = base.len, tl = targ.len;
    so_int b0 = 0, bi = 0, t0 = 0, ti = 0;
    for (;;) {
        while (bi < bl && base.data[bi] != filepath_separator) bi++;
        while (ti < tl && targ.data[ti] != filepath_separator) ti++;
        so_string bw = {base.data + b0, bi - b0}, tw = {targ.data + t0, ti - t0};
        if (!filepath__same_word(tw, bw)) break;
        if (bi < bl) bi++;
        if (ti < tl) ti++;
        b0 = bi;
        t0 = ti;
    }
    if (str_eq((so_string){base.data + b0, bi - b0}, so_str(".."))) return &filepath_err_rel;
    if (b0 == bl) {
        *out = copy_alloc(a, (so_string){targ.data + t0, tl - t0});
        return NULL;
    }

    // Base elements left. Must go up before going down.
    so_int seps = 0;
    for (so_int i = b0; i < bl; i++) {
        if (base.data[i] == filepath_separator) seps++;
    }
    // seps < bl, and bl and tl fit in memory, so this doesn't overflow.
    so_int size = 2 + seps * 3;
    if (tl != t0) size += 1 + tl - t0;
    so_int cap = size + 2;  // room to clean in place
    so_byte* buf = mem_alloc(a, cap, 1);
    so_int n = 0;
    buf[n++] = '.';
    buf[n++] = '.';
    for (so_int i = 0; i < seps; i++) {
        buf[n++] = filepath_separator;
        buf[n++] = '.';
        buf[n++] = '.';
    }
    if (t0 != tl) {
        buf[n++] = filepath_separator;
        memcpy(buf + n, targ.data + t0, (size_t)(tl - t0));
        n += tl - t0;
    }
    n = clean_into(buf, (so_string){buf, n});
    *out = shrink(a, buf, cap, n);
    return NULL;
}

so_error* filepath_rel(mem_allocator* a, so_string base_path, so_string targ_path, so_string* out) {
    so_int base_vol_len = filepath__volume_len(base_path);
    so_int targ_vol_len = filepath__volume_len(targ_path);
    so_string base = clean_alloc(a, base_path);
    so_string targ = clean_alloc(a, targ_path);
    // Cleaning keeps the volume name, with slashes replaced by separators,
    // as in Go's VolumeName.
    so_string base_vol = {base.data, base_vol_len};
    so_string targ_vol = {targ.data, targ_vol_len};
    so_string result = {0};
    so_error* err = rel(a, base, targ, base_vol, targ_vol, &result);
    mem_free(a, (void*)base.data, base_path.len + 2, 1);
    mem_free(a, (void*)targ.data, targ_path.len + 2, 1);
    if (out != NULL) {
        *out = result;
    } else {
        mem_delete_string(a, result);
    }
    return err;
}

so_string filepath_base(so_string p) {
    if (p.len == 0) return so_str(".");
    // Strip trailing slashes.
    while (p.len > 0 && filepath_is_separator(p.data[p.len - 1])) p.len--;
    // Throw away volume name
    so_int vol = filepath__volume_len(p);
    p = (so_string){p.data + vol, p.len - vol};
    // Find the last element
    so_int i = last_separator(p, 0);
    if (i >= 0) p = (so_string){p.data + i + 1, p.len - i - 1};
    // If empty now, it had only slashes.
    if (p.len == 0) return (so_string){&separator, 1};
    return p;
}

so_string filepath_dir(so_bytes buf, so_string p) {
    so_assert(buf.len - 2 >= p.len, "filepath_dir: buffer too short");
    so_int vol = filepath__volume_len(p);
    so_int i = last_separator(p, vol);
    // Clean the directory part after the volume name, then put the volume
    // name before it, with slashes replaced by separators.
    so_int n = clean_into(buf.data + vol, (so_string){p.data + vol, i + 1 - vol});
    memmove(buf.data, p.data, (size_t)vol);
    replace_byte(buf.data, vol, '/', filepath_separator);
    if (n == 1 && buf.data[vol] == '.' && vol > 2) {
        // must be UNC
        return (so_string){buf.data, vol};
    }
    return (so_string){buf.data, vol + n};
}

so_string filepath_volume_name(so_string p) {
    return (so_string){p.data, filepath__volume_len(p)};
}
