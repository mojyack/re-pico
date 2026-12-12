#include <noxx/array.hpp>

#include "hw/q32dsp.hpp"
#include "hw/rom.hpp"
#include "irq.hpp"

namespace irq {
namespace {
constexpr auto max_irqs = 64;
// the sdk's IRQ_MEM_ADDR, also used by the mask rom
auto& vectors = *(volatile Handler (*)[max_irqs])0x31f00;

struct Saved {
    Handler handler;
    u8      config; // the 4 bits in ICFG
    bool    valid;
};

auto saved = noxx::Array<Saved, max_irqs>();

auto icfg(const u8 index) -> v32& {
    return (&Q32DSP_REGS.icfg00)[index / 8];
}

auto get_config(const u8 index) -> u8 {
    return (icfg(index) >> (index % 8 * 4)) & 0x0f;
}

auto set_config(const u8 index, const u8 config) -> void {
    const auto shift = index % 8 * 4;
    auto&      reg   = icfg(index);
    reg              = (reg & ~(u32(0x0f) << shift)) | u32(config) << shift;
}

auto save(const u8 index) -> void {
    auto& s = saved[index];
    if(!s.valid) {
        s = {vectors[index], get_config(index), true};
    }
}
} // namespace

auto disable() -> void {
    local_irq_disable_rom();
}

auto enable() -> void {
    local_irq_enable_rom();
}

auto install(const u8 index, const u8 priority, const Handler handler) -> void {
    const auto lock = Lock();
    save(index);
    vectors[index] = handler;
    set_config(index, u8((priority & 7) << 1 | 1));
}

auto uninstall(const u8 index) -> void {
    const auto lock = Lock();
    save(index);
    set_config(index, 0);
}

auto restore() -> void {
    const auto lock = Lock();
    for(auto i = 0; i < max_irqs; i += 1) {
        auto& s = saved[i];
        if(s.valid) {
            set_config(u8(i), 0);
            vectors[i] = s.handler;
            set_config(u8(i), s.config);
            s.valid = false;
        }
    }
}
} // namespace irq
