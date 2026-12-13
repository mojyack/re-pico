#pragma once
#include <noxx/int.hpp>

#include "address-map.hpp"

namespace hw::rom {
struct Layout {
    u32 initial_stack;
    u32 reset_handler;
    u32 nmi_handler;
    u32 hard_fault_handler;
    u8  magic[3];
    u8  version;
    u16 func_table;
    u16 data_table;
    u16 table_lookup;
};

namespace code {
constexpr auto code(const char (&c)[3]) -> u32 {
    return c[1] << 8 | c[0];
}

// function codes

// bits
constexpr auto popcount32 = code("P3");
constexpr auto reverse32  = code("R3");
constexpr auto clz32      = code("L3"); // 0b00010 -> 3 0b00000 -> 32
constexpr auto ctz32      = code("T3"); // 0b00010 -> 1 0b00000 -> 32
// memory
constexpr auto memset   = code("MS");
constexpr auto memset4  = code("S4"); // word aligned fast memset
constexpr auto memcpy   = code("MC");
constexpr auto memcpy44 = code("C4"); // word aligned fast memcpy
// flash
constexpr auto connect_internal_flash = code("IF");
constexpr auto flash_exit_xip         = code("EX");
constexpr auto flash_range_program    = code("RP");
constexpr auto flash_flush_cache      = code("FC");
constexpr auto flash_enter_cmd_xip    = code("CX");
// debug
constexpr auto debug_trampoline     = code("DT");
constexpr auto debug_trampoline_end = code("DE");
// misc
constexpr auto reset_to_usb_boot = code("UB");
constexpr auto wait_for_vector   = code("WV");

// data codes

constexpr auto copyright_string  = code("CR");
constexpr auto git_version       = code("GR");
constexpr auto fplib_start       = code("FS");
constexpr auto soft_float_table  = code("SF");
constexpr auto fplib_end         = code("FE");
constexpr auto soft_double_table = code("SD"); // v2
} // namespace code

#define ROM (*(hw::rom::Layout*)(ROM_BASE))

inline auto lookup(const u16 table, const u32 code) -> void* {
    using lookup_table_fn = void*(u16 * table, u32 code);
    return ((lookup_table_fn*)u32(ROM.table_lookup))((u16*)u32(table), code);
}

inline auto lookup_func(const u32 code) -> void* {
    return lookup(ROM.func_table, code);
}

inline auto lookup_data(const u32 code) -> void* {
    return lookup(ROM.data_table, code);
}

// looked up by the first call (rom.cpp)
extern u8* (*memset)(u8* ptr, u8 c, u32 n);
extern u8* (*memset4)(u8* ptr, u8 c, u32 n);
extern u8* (*memcpy)(u8* dest, const u8* src, u32 n);
extern u8* (*memcpy44)(u8* dest, const u8* src, u32 n);

// only types
using connect_internal_flash = void(void);
using flash_exit_xip         = void(void);
using flash_range_erase      = void(u32 addr, usize count, u32 block_size, u8 block_cmd);
using flash_range_program    = void(u32 addr, const u8* data, usize count);
using flash_flush_cache      = void(void);
using flash_enter_cmd_xip    = void(void);
using reset_to_usb_boot      = void(u32 gpio_activity_pin_mask, u32 disable_interface_mask);
} // namespace hw::rom
