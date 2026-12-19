// Platform-specific parts of the filepath package, private to it.
// Implemented in sys_posix.c and sys_windows.c.
#pragma once

#include "so/filepath/filepath.h"

// filepath__volume_len returns the length of the leading volume name
// on Windows. It returns 0 elsewhere.
so_int filepath__volume_len(so_string p);

// filepath__post_clean adjusts the w-byte result of cleaning a path to
// avoid turning a relative path into an absolute or rooted one, and returns
// the new length. out has room for 2 more bytes. end is the end of the bytes
// cleaning wrote to out, including those it backtracked over; vol is the
// volume name length; changed reports whether cleaning changed the path.
so_int filepath__post_clean(so_byte* out, so_int w, so_int end, so_int vol, bool changed);

// filepath__join writes the elements of elems joined with separators to out,
// before cleaning, and returns the length. out has room for the sum of
// the element lengths, plus elems.len + 1 bytes.
so_int filepath__join(so_byte* out, so_strings elems);

// filepath__same_word reports whether a and b are the same path element
// (case-insensitively on Windows).
bool filepath__same_word(so_string a, so_string b);
