// interrupts of the pi32v2 core (q32dsp): a ram vector table and 4 bits per irq in ICFG0..7
// (bit 0 enable, bits 1-3 priority).
// in the mask rom's download mode the rom owns the table and uses irq 7 (timer3, clock calibration) and
// irq 9 (usb, its download protocol). install() keeps the previous entry, restore() puts it back before
// ram_entry returns to the rom.
#pragma once
#include <noxx/int.hpp>

namespace irq {
// the sdk's asm/hwi.h
namespace index {
constexpr auto timer0   = u8(4);
constexpr auto timer1   = u8(5);
constexpr auto timer2   = u8(6);
constexpr auto timer3   = u8(7);
constexpr auto usb_ctrl = u8(9);
constexpr auto timer4   = u8(54);
constexpr auto timer5   = u8(55);
} // namespace index

using Handler = void (*)();

// handlers are functions with [[gnu::interrupt]]
auto install(u8 index, u8 priority, Handler handler) -> void;
auto uninstall(u8 index) -> void;
// put back all entries changed by install() / uninstall()
auto restore() -> void;

// critical section, nests. through the rom's functions: the rom's p33 functions use the same counter,
// a plain cli / sti around them would be undone by their sti.
auto disable() -> void;
auto enable() -> void;

struct Lock {
    Lock() {
        disable();
    }
    ~Lock() {
        enable();
    }
    Lock(const Lock&)                    = delete;
    auto operator=(const Lock&) -> Lock& = delete;
};
} // namespace irq
