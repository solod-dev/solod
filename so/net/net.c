// Copyright 2009 The Go Authors. All rights reserved.
// Use of this source code is governed by a BSD-style
// license that can be found in the LICENSE file.

#include "so/net/net.h"
#include "so/strings/strings.h"

so_error net_err_missing_port = errors_new("net: missing port in address");
so_error net_err_missing_bracket = errors_new("net: missing ']' in address");
so_error net_err_too_many_colons = errors_new("net: too many colons in address");
so_error net_err_unexpected_bracket = errors_new("net: unexpected '[' or ']' in address");

so_error* net_split_host_port(so_string hostport, so_string* host, so_string* port) {
    *host = (so_string){0};
    *port = (so_string){0};
    so_int i = strings_last_index_byte(hostport, ':');
    if (i < 0) return &net_err_missing_port;

    so_string h;
    so_int j = 0, k = 0;  // no '[' before j and no ']' before k
    if (hostport.data[0] == '[') {
        // Expect the first ']' just before the last ':'.
        so_int end = strings_index_byte(hostport, ']');
        if (end < 0) return &net_err_missing_bracket;
        if (end + 1 == hostport.len) return &net_err_missing_port;  // no ':' after ']'
        if (end + 1 != i) {
            // Either ']' isn't followed by a colon, or it is followed by
            // a colon that is not the last one.
            return hostport.data[end + 1] == ':' ? &net_err_too_many_colons : &net_err_missing_port;
        }
        h = so_string_slice(hostport, 1, end);
        j = 1;
        k = end + 1;
    } else {
        h = so_string_slice(hostport, 0, i);
        if (strings_index_byte(h, ':') >= 0) return &net_err_too_many_colons;
    }
    if (strings_index_byte(so_string_slice(hostport, j, hostport.len), '[') >= 0 ||
        strings_index_byte(so_string_slice(hostport, k, hostport.len), ']') >= 0) {
        return &net_err_unexpected_bracket;
    }
    *host = h;
    *port = so_string_slice(hostport, i + 1, hostport.len);
    return NULL;
}

so_string net_join_host_port(so_bytes buf, so_string host, so_string port) {
    so_bytes b = so_slice(buf, 0, 0);
    // A host with colons is taken to be a literal IPv6 address.
    if (strings_index_byte(host, ':') >= 0) {
        b = so_append(b, '[');
        b = so_extend(b, host);
        b = so_append(b, ']');
    } else {
        b = so_extend(b, host);
    }
    b = so_append(b, ':');
    b = so_extend(b, port);
    return so_bytes_string(b);
}
