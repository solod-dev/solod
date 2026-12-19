// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Package filepath implements utility routines for manipulating filename
// paths in a way compatible with the target operating system-defined file
// paths. Ported from Go's path/filepath.
//
// The filepath package uses either forward slashes or backslashes,
// depending on the operating system. To process paths such as URLs
// that always use forward slashes regardless of the operating
// system, see the path package.
#pragma once

#include "so/builtin/builtin.h"
#include "so/mem/mem.h"

// --- Separators ---

#if defined(_WIN32)
#define filepath_separator '\\'      // OS-specific path separator
#define filepath_list_separator ';'  // OS-specific path list separator
#else
#define filepath_separator '/'       // OS-specific path separator
#define filepath_list_separator ':'  // OS-specific path list separator
#endif

// filepath_is_separator reports whether c is a directory separator
// character. On Windows, both slash and backslash are separators.
static inline bool filepath_is_separator(so_byte c) {
#if defined(_WIN32)
    return c == '\\' || c == '/';
#else
    return c == '/';
#endif
}

// --- Errors ---

// filepath_err_rel reports that filepath_rel can't make the target path
// relative to the base path.
extern so_error filepath_err_rel;

// --- Lexical processing ---

// filepath_clean returns the shortest path name equivalent to p
// by purely lexical processing. It applies the following rules
// iteratively until no further processing can be done:
//
//  1. Replace multiple separator elements with a single one.
//  2. Eliminate each . path name element (the current directory).
//  3. Eliminate each inner .. path name element (the parent directory)
//     along with the non-.. element that precedes it.
//  4. Eliminate .. elements that begin a rooted path:
//     that is, replace "/.." by "/" at the beginning of a path,
//     assuming the separator is '/'.
//
// The returned path ends in a slash only if it represents a root directory,
// such as "/" on Unix or `C:\` on Windows.
//
// Finally, any occurrences of slash are replaced by filepath_separator.
//
// If the result of this process is an empty string, filepath_clean
// returns the string ".".
//
// On Windows, filepath_clean does not modify the volume name other than to
// replace occurrences of "/" with `\`. For example, filepath_clean of
// "//host/share/../x" returns `\\host\share\x`.
//
// On Windows, filepath_clean may lengthen a path to keep it relative:
// "C:" becomes "C:.", and `a\..\c:` becomes `.\c:`, not the absolute "c:".
//
// The result is written to buf, which must hold at least p.len + 2 bytes,
// and may be p's own bytes.
so_string filepath_clean(so_bytes buf, so_string p);

// filepath_to_slash returns the result of replacing each separator character
// in p with a slash ('/') character. Multiple separators are
// replaced by multiple slashes.
//
// The result is written to buf, which must hold at least p.len bytes,
// and may be p's own bytes.
so_string filepath_to_slash(so_bytes buf, so_string p);

// filepath_from_slash returns the result of replacing each slash ('/')
// character in p with a separator character. Multiple slashes are
// replaced by multiple separators.
//
// The result is written to buf, which must hold at least p.len bytes,
// and may be p's own bytes.
so_string filepath_from_slash(so_bytes buf, so_string p);

// filepath_split splits p immediately following the final separator,
// separating it into a directory and file name component.
// If there is no separator in p, filepath_split returns an empty dir
// and file set to p.
//
// The returned values have the property that p = dir+file.
// Both are views into p. Either out-param may be NULL.
void filepath_split(so_string p, so_string* dir, so_string* file);

// filepath_join joins any number of path elements into a single path,
// separating them with an OS specific separator. Empty elements
// are ignored. The result is cleaned. However, if elems is empty or
// all its elements are empty, filepath_join returns an empty string.
// On Windows, the result will only be a UNC path if the first
// non-empty element is a UNC path.
//
// The returned string is allocated; the caller owns it.
so_string filepath_join(mem_allocator* a, so_strings elems);

// filepath_ext returns the file name extension used by p.
// The extension is the suffix beginning at the final dot
// in the final element of p; it is empty if there is no dot.
//
// The returned string is a view into p.
so_string filepath_ext(so_string p);

// filepath_is_abs reports whether p is absolute.
bool filepath_is_abs(so_string p);

// filepath_rel returns a relative path that is lexically equivalent to targ
// when joined to base with an intervening separator. That is,
// filepath_join(base, rel) is equivalent to targ itself.
//
// The returned path will always be relative to base, even if base and
// targ share no elements. filepath_rel cleans the result.
//
// It returns filepath_err_rel if targ can't be made relative to base
// or if knowing the current working directory would be necessary
// to compute it.
//
// The path in *rel is allocated; the caller owns it.
so_error* filepath_rel(mem_allocator* a, so_string base, so_string targ, so_string* rel);

// filepath_base returns the last element of p.
// Trailing path separators are removed before extracting the last element.
// If p is empty, filepath_base returns ".".
// If p consists entirely of separators, filepath_base returns a single
// separator.
//
// The returned string is a view into p, or a static string.
so_string filepath_base(so_string p);

// filepath_dir returns all but the last element of p, typically the path's
// directory. After dropping the final element, filepath_dir cleans the path
// and trailing slashes are removed.
// If p is empty, filepath_dir returns ".".
// If p consists entirely of separators, filepath_dir returns a single
// separator. The returned path does not end in a separator unless it
// is the root directory.
//
// Like filepath_clean, the result is written to buf, which must hold
// at least p.len + 2 bytes, and may be p's own bytes.
so_string filepath_dir(so_bytes buf, so_string p);

// filepath_volume_name returns leading volume name.
// Given "C:\foo\bar" it returns "C:" on Windows.
// Given "\\host\share\foo" it returns "\\host\share".
// On other platforms it returns "".
//
// Unlike Go's VolumeName, the result is a view into p, so slashes in it
// are not replaced by separators: "//host/share" stays as is.
so_string filepath_volume_name(so_string p);

// --- Absolute paths ---

#if __STDC_HOSTED__

// filepath_abs returns an absolute representation of p.
// If p is not absolute it will be joined with the current
// working directory to turn it into an absolute path. The absolute
// path name for a given file is not guaranteed to be unique.
// filepath_abs cleans the result.
//
// The path in *abs is allocated; the caller owns it.
so_error* filepath_abs(mem_allocator* a, so_string p, so_string* abs);

#endif  // __STDC_HOSTED__
