// mask rom functions (addresses in rom.ld)
#pragma once
#include <noxx/int.hpp>

extern "C" {
auto memcpy(void* dest, const void* src, usize size) -> void*;
auto memmove(void* dest, const void* src, usize size) -> void*;
auto memcmp(const void* a, const void* b, usize size) -> int;
auto memset(void* dest, int c, usize size) -> void*;
auto strlen(const char* str) -> usize;
}
