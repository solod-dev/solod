// Copyright 2010 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Windows parts of the filepath package.
#if defined(_WIN32)

#include "so/filepath/filepath.h"
#include "so/filepath/sys.h"
#include "so/os/os.h"
#include "so/strings/strings.h"

#include <windows.h>

static so_byte to_upper(so_byte c) {
    if ('a' <= c && c <= 'z') return (so_byte)(c - ('a' - 'A'));
    return c;
}

// path_has_prefix_fold tests whether the path s begins with prefix,
// ignoring case and treating all path separators as equivalent.
// If s is longer than prefix, then s[prefix.len] must be a path separator.
static bool path_has_prefix_fold(so_string s, so_string prefix) {
    if (s.len < prefix.len) return false;
    for (so_int i = 0; i < prefix.len; i++) {
        if (filepath_is_separator(prefix.data[i])) {
            if (!filepath_is_separator(s.data[i])) return false;
        } else if (to_upper(prefix.data[i]) != to_upper(s.data[i])) {
            return false;
        }
    }
    if (s.len > prefix.len && !filepath_is_separator(s.data[prefix.len])) return false;
    return true;
}

// unc_len returns the length of the volume prefix of a UNC path.
// prefix_len is the prefix prior to the start of the UNC host;
// for example, for "//host/share", the prefix_len is len("//")==2.
static so_int unc_len(so_string p, so_int prefix_len) {
    int count = 0;
    for (so_int i = prefix_len; i < p.len; i++) {
        if (filepath_is_separator(p.data[i])) {
            count++;
            if (count == 2) return i;
        }
    }
    return p.len;
}

// cut_path slices p around the first path separator. It returns the length
// of the part before it, or -1 if there is no separator.
static so_int cut_path(so_string p) {
    for (so_int i = 0; i < p.len; i++) {
        if (filepath_is_separator(p.data[i])) return i;
    }
    return -1;
}

// valid_volume_name_len returns n if p[:n] is a valid Windows volume name.
// If the volume name contains a ".." path component, it returns 0.
static so_int valid_volume_name_len(so_string p, so_int n) {
    so_string rest = {p.data, n};
    while (rest.len > 0) {
        so_int i = cut_path(rest);
        so_int part = i < 0 ? rest.len : i;
        if (part == 2 && rest.data[0] == '.' && rest.data[1] == '.') return 0;
        if (i < 0) break;
        rest = (so_string){rest.data + i + 1, rest.len - i - 1};
    }
    return n;
}

// See:
// https://learn.microsoft.com/en-us/dotnet/standard/io/file-path-formats
// https://googleprojectzero.blogspot.com/2016/02/the-definitive-guide-on-win32-to-nt.html
so_int filepath__volume_len(so_string p) {
    if (p.len >= 2 && p.data[1] == ':') {
        // Path starts with a drive letter.
        //
        // Not all Windows functions necessarily enforce the requirement that
        // drive letters be in the set A-Z, and we don't try to here.
        //
        // We don't handle the case of a path starting with a non-ASCII
        // character, in which case the "drive letter" might be multiple
        // bytes long.
        return 2;
    }
    if (p.len == 0 || !filepath_is_separator(p.data[0])) {
        // Path does not have a volume component.
        return 0;
    }
    if (path_has_prefix_fold(p, so_str("\\\\.")) || path_has_prefix_fold(p, so_str("\\\\?")) ||
        path_has_prefix_fold(p, so_str("\\??"))) {
        // Path starts with a device prefix: \\.\ for Local Device paths,
        // or \\?\ or \??\ for Root Local Device paths.
        if (p.len == 3) return 3;  // exactly \\., \\?, or \??
        so_string rest = {p.data + 4, p.len - 4};
        if (path_has_prefix_fold(rest, so_str("UNC"))) {
            // We're going to treat the UNC host and share as part of the
            // volume prefix for historical reasons, but this isn't really
            // principled; Windows's own GetFullPathName will happily remove
            // the first component of the path in this space, converting
            // \\.\unc\a\b\..\c into \\.\unc\a\c.
            return valid_volume_name_len(p, unc_len(p, 8));  // len(`\\.\UNC\`)
        }
        // We treat the next component after the device prefix as
        // part of the volume name, which means filepath_clean(`\\?\c:\`)
        // won't remove the trailing \. (See Go issue #64028.)
        so_int i = cut_path(rest);
        if (i < 0) return valid_volume_name_len(p, p.len);
        return valid_volume_name_len(p, 4 + i);
    }
    if (p.len >= 2 && filepath_is_separator(p.data[1])) {
        // Path starts with \\, and is a UNC path.
        return valid_volume_name_len(p, unc_len(p, 2));
    }
    return 0;
}

static void prepend(so_byte* out, so_int w, so_byte c0, so_byte c1) {
    memmove(out + 2, out, (size_t)w);
    out[0] = c0;
    out[1] = c1;
}

so_int filepath__post_clean(so_byte* out, so_int w, so_int end, so_int vol, bool changed) {
    if (vol != 0 || !changed) return w;
    // Like Go, look at all the bytes cleaning wrote, not only the w bytes
    // of the result: Go checks its whole scratch buffer, whose bytes past
    // end are zero. This only adds a harmless prefix in more cases: Go
    // cleans `\a\..\??\..` to `\.\`, not `\`.
    //
    // If a ':' appears in the path element at the start of a path,
    // insert a .\ at the beginning to avoid converting relative paths
    // like a/../c: into c:.
    for (so_int i = 0; i < end; i++) {
        if (filepath_is_separator(out[i])) break;
        if (out[i] == ':') {
            prepend(out, w, '.', '\\');
            return w + 2;
        }
    }
    // If a path begins with \??\, insert a \. at the beginning
    // to avoid converting paths like \a\..\??\c:\x into \??\c:\x
    // (equivalent to c:\x).
    if (end >= 3 && filepath_is_separator(out[0]) && out[1] == '?' && out[2] == '?') {
        prepend(out, w, '\\', '.');
        return w + 2;
    }
    return w;
}

bool filepath_is_abs(so_string p) {
    so_int l = filepath__volume_len(p);
    if (l == 0) return false;
    // If the volume name starts with a double slash, this is an absolute path.
    if (filepath_is_separator(p.data[0]) && filepath_is_separator(p.data[1])) return true;
    if (l == p.len) return false;
    return filepath_is_separator(p.data[l]);
}

so_int filepath__join(so_byte* out, so_strings elems) {
    so_int n = 0;
    so_byte last = 0;
    for (so_int i = 0; i < elems.len; i++) {
        so_string e = elems.data[i];
        if (n == 0) {
            // Add the first non-empty path element unchanged.
        } else if (filepath_is_separator(last)) {
            // If the path ends in a slash, strip any leading slashes from the
            // next path element to avoid creating a UNC path (any path
            // starting with "\\") from non-UNC elements.
            //
            // The correct behavior for join when the first element is an
            // incomplete UNC path (for example, "\\") is underspecified.
            // We currently join subsequent elements so join("\\", "host",
            // "share") produces "\\host\share".
            while (e.len > 0 && filepath_is_separator(e.data[0])) {
                e.data++;
                e.len--;
            }
            // If the path is \ and the next path element is ??,
            // add an extra .\ to create \.\?? rather than \??\ (a device path).
            // (a Root Local Device path).
            if (n == 1 && e.len >= 2 && e.data[0] == '?' && e.data[1] == '?' &&
                (e.len == 2 || filepath_is_separator(e.data[2]))) {
                out[n++] = '.';
                out[n++] = '\\';
            }
        } else if (last == ':') {
            // If the path ends in a colon, keep the path relative to the
            // current directory on a drive and don't add a separator.
            // Preserve leading slashes in the next path element, which may
            // make the path absolute.
            //
            //	join(`C:`, `f`) = `C:f`
            //	join(`C:`, `\f`) = `C:\f`
        } else {
            // In all other cases, add a separator between elements.
            out[n++] = '\\';
            last = '\\';
        }
        if (e.len > 0) {
            memcpy(out + n, e.data, (size_t)e.len);
            n += e.len;
            last = e.data[e.len - 1];
        }
    }
    return n;
}

bool filepath__same_word(so_string a, so_string b) {
    return strings_equal_fold(a, b);
}

so_error* filepath_abs(mem_allocator* a, so_string p, so_string* abs) {
    // GetFullPathNameW fails on an empty path, so use "." to return
    // the working directory, as Go does.
    if (p.len == 0) p = so_str(".");
    if (p.len > os_max_path_len) return &os_err_invalid;
    wchar_t wpath[os_max_path_len + 1];
    int wn = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char*)p.data, (int)p.len, wpath,
                                 os_max_path_len);
    if (wn <= 0) return &os_err_invalid;
    wpath[wn] = 0;
    if (wcslen(wpath) != (size_t)wn) return &os_err_invalid;  // NUL in p

    wchar_t wfull[os_max_path_len + 1];
    DWORD n = GetFullPathNameW(wpath, so_countof(wfull), wfull, NULL);
    if (n == 0 || n >= so_countof(wfull)) return &os_err_invalid;
    char full[os_max_path_len];
    int m = WideCharToMultiByte(CP_UTF8, 0, wfull, (int)n, full, os_max_path_len, NULL, NULL);
    if (m <= 0) return &os_err_invalid;

    so_string elems[] = {{(const so_byte*)full, m}};
    so_string s = filepath_join(a, so_make_slice(so_strings, elems));
    if (abs != NULL) {
        *abs = s;
    } else {
        mem_delete_string(a, s);
    }
    return NULL;
}

#endif  // _WIN32
