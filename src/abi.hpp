// the runtime functions of abi.cpp that the soc code calls
#pragma once
#include <noxx/int.hpp>

extern "C" {
auto __aeabi_memcpy(void* dest, const void* src, usize size) -> void;
auto __aeabi_memset(void* dest, usize size, int value) -> void;
auto strlen(const char* str) -> usize;
}
