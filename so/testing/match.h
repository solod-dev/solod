// Private functions shared by the test and benchmark runners.
#pragma once

#include "so/builtin/builtin.h"

// testing__matches reports whether the full name suite.name starts with filter.
// A NULL filter matches every name.
bool testing__matches(const char* suite, const char* name, const char* filter);
