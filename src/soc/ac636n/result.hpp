// result block of a ram run: the host (tools/ac636n/ram.py) finds it by the symbol ram_result,
// clears it, calls ram_entry and reads it back after the call returns.
// noxx::console_out appends to the log (there is no console on ac636n yet).
#pragma once
#include <noxx/int.hpp>

namespace result {
constexpr auto magic    = u32(0x52524352); // "RCRR"
constexpr auto log_size = 2048;

enum class State : u32 {
    Started  = 1, // ram_entry ran, the app did not return
    Returned = 2, // app_main returned
};

struct Result {
    u32  magic;
    u32  state;
    u32  log_length; // bytes in log, the rest was dropped when it exceeds log_size
    u32  heap_used;  // heap chunks in use after app_main
    char log[log_size];
};
} // namespace result

extern "C" volatile result::Result ram_result;
