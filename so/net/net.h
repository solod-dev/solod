// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

// Package net provides basic networking. Ported from Go's net.
#pragma once

#include "so/builtin/builtin.h"

// --- Errors ---

// net_err_missing_port reports an address without a port.
extern so_error net_err_missing_port;

// net_err_missing_bracket reports an IPv6 literal without its closing ']'.
extern so_error net_err_missing_bracket;

// net_err_too_many_colons reports an unbracketed address with more than
// one colon.
extern so_error net_err_too_many_colons;

// net_err_unexpected_bracket reports a '[' or ']' out of place. Go
// reports the two brackets with separate messages.
extern so_error net_err_unexpected_bracket;

// --- Host and port ---

// net_split_host_port splits a network address of the form "host:port",
// "host%zone:port", "[host]:port" or "[host%zone]:port" into host (or
// host%zone) and port, which are views into hostport. On failure, it
// stores empty strings and returns one of the errors above.
//
// A literal IPv6 address in hostport must be enclosed in square brackets,
// as in "[::1]:80". Neither host nor port is validated: "a b:c" splits
// into "a b" and "c".
so_error* net_split_host_port(so_string hostport, so_string* host, so_string* port);

// net_join_host_port combines host and port into a network address of
// the form "host:port", or "[host]:port" if host contains a colon, as a
// literal IPv6 address does. It writes the result to the start of buf and
// returns a view of it. buf needs at most host.len+port.len+3 bytes.
so_string net_join_host_port(so_bytes buf, so_string host, so_string port);
