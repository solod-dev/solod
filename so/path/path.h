// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Package path implements utility routines for manipulating slash-separated
// paths. Ported from Go's path.
//
// The path package should only be used for paths separated by forward
// slashes, such as the paths in URLs. This package does not deal with
// Windows paths with drive letters or backslashes.
#pragma once

#include "so/builtin/builtin.h"
#include "so/mem/mem.h"

// path_clean returns the shortest path name equivalent to p
// by purely lexical processing. It applies the following rules
// iteratively until no further processing can be done:
//
//  1. Replace multiple slashes with a single slash.
//  2. Eliminate each . path name element (the current directory).
//  3. Eliminate each inner .. path name element (the parent directory)
//     along with the non-.. element that precedes it.
//  4. Eliminate .. elements that begin a rooted path:
//     that is, replace "/.." by "/" at the beginning of a path.
//
// The returned path ends in a slash only if it is the root "/".
// If the result of this process is an empty string, path_clean
// returns the string ".".
//
// The result is written to buf, which must hold at least p.len bytes;
// a cleaned path is never longer than p. buf may be p's own bytes,
// to clean p in place. An empty p gives a static ".", not in buf.
so_string path_clean(so_bytes buf, so_string p);

// path_split splits p immediately following the final slash,
// separating it into a directory and file name component.
// If there is no slash in p, path_split returns an empty dir and
// file set to p.
//
// The returned values have the property that p = dir+file.
// Both are views into p. Either out-param may be NULL.
void path_split(so_string p, so_string* dir, so_string* file);

// path_join joins any number of path elements into a single path,
// separating them with slashes. Empty elements are ignored.
// The result is cleaned. However, if elems is empty or all its
// elements are empty, path_join returns an empty string.
//
// The returned string is allocated; the caller owns it.
so_string path_join(mem_allocator* a, so_strings elems);

// path_ext returns the file name extension used by p.
// The extension is the suffix beginning at the final dot
// in the final slash-separated element of p;
// it is empty if there is no dot.
//
// The returned string is a view into p.
so_string path_ext(so_string p);

// path_base returns the last element of p.
// Trailing slashes are removed before extracting the last element.
// If p is empty, path_base returns ".".
// If p consists entirely of slashes, path_base returns "/".
//
// The returned string is a view into p, or a static "." or "/".
so_string path_base(so_string p);

// path_is_abs reports whether p is absolute.
static inline bool path_is_abs(so_string p) {
    return p.len > 0 && p.data[0] == '/';
}

// path_dir returns all but the last element of p, typically the path's
// directory. After dropping the final element using path_split, the path
// is cleaned and trailing slashes are removed.
// If p is empty, path_dir returns ".".
// If p consists entirely of slashes followed by non-slash bytes, path_dir
// returns a single slash. In any other case, the returned path does not
// end in a slash.
//
// Like path_clean, the result is written to buf, which must hold at least
// p.len bytes and may be p's own bytes. An empty p gives a static ".",
// not in buf.
so_string path_dir(so_bytes buf, so_string p);
