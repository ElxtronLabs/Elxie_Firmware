#pragma once
// ESP-IDF's newlib provides strlcpy; older glibc hosts do not.
// This compile-only check needs the declaration, not a replacement implementation.
#include_next <string.h>
extern "C" size_t strlcpy(char* dest, const char* src, size_t size);
