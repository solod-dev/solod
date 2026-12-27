#include "so/json/json.h"

so_error json_err_depth = errors_new("json: nesting too deep");
so_error json_err_kind = errors_new("json: wrong token kind");
so_error json_err_non_finite = errors_new("json: non-finite number");
so_error json_err_syntax = errors_new("json: invalid syntax");
so_error json_err_too_long = errors_new("json: token too long");
so_error json_err_value = errors_new("json: invalid token value");
