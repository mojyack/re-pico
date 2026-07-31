#include <noxx/int.hpp>

extern "C" {
__attribute__((weak)) auto __aeabi_uidiv(uint numerator, uint denominator) -> uint;
__attribute__((weak)) auto __aeabi_idiv(int numerator, int denominator) -> int;
__attribute__((weak)) auto __aeabi_uidivmod(uint numerator, uint denominator) -> u64;
__attribute__((weak)) auto __aeabi_idivmod(int numerator, int denominator) -> u64;
__attribute__((weak)) auto __udivmoddi4(u64 numerator, u64 denominator, u64* remainder) -> u64;
__attribute__((weak)) auto __aeabi_uldivmod(u64 numerator, u64 denominator) -> u64;
__attribute__((weak)) auto __aeabi_memcpy(void* dest, const void* src, usize size) -> void;
__attribute__((weak)) auto __aeabi_memcpy4(void* dest, const void* src, usize size) -> void;
__attribute__((weak)) auto __aeabi_memcpy8(void* dest, const void* src, usize size) -> void;
__attribute__((weak)) auto __aeabi_memset(void* dest, usize size, int value) -> void;
__attribute__((weak)) auto __aeabi_memset4(void* dest, usize size, int value) -> void;
__attribute__((weak)) auto __aeabi_memset8(void* dest, usize size, int value) -> void;
__attribute__((weak)) auto __aeabi_memclr(void* dest, usize size) -> void;
__attribute__((weak)) auto __aeabi_memclr4(void* dest, usize size) -> void;
__attribute__((weak)) auto __aeabi_memclr8(void* dest, usize size) -> void;
__attribute__((weak)) auto __aeabi_llsr(u64 value, int shift) -> u64;
__attribute__((weak)) auto __aeabi_llsl(u64 value, int shift) -> u64;

__attribute__((weak)) auto strlen(const char* str) -> usize;
}
