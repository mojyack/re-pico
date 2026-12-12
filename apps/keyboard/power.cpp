// power: usb power (LDO5V) with the usb device and the charger, the battery, the slide switch, the idle
// time, the usb rest and the soft-off (hanlinyue-freex DESIGN.md §11, platform/jl/power.c).
// - LDO5V as the sdk's ldo5v_detect(): above VBAT for 100 ms = in (charger on, the usb device up),
//   below the plug-out level for 240 ms = out (both off), in between for 100 ms = "keep" (charger off)
// - charger: on while usb power is in; "full" (its flag, LDO5V above 4.5 V, VBAT at most 100 mV below the
//   full voltage, 5 checks in a row) turns it off until usb power goes. the chip runs from VBAT only:
//   with "full" and usb power, VBAT below recharge_mv for recharge_ms starts it again (a top-up)
// - the idle time (no key edge) ends in the soft-off without usb power, in the usb rest with it
// - soft-off: wake-up by any key and by an LDO5V edge; the chip boots from the start
#include <hal/usb.hpp>
#include <noxx/array.hpp>

#include "../../src/soc/ac636n/hal/adc.hpp"
#include "../../src/soc/ac636n/hal/power.hpp"
#include "../../src/soc/ac636n/print.hpp"
#include "../../src/soc/ac636n/startup.hpp"
#include "keyboard.hpp"

namespace kb::power {
namespace {
namespace hw = ::power;

constexpr auto tick_ms            = u32(1000);
constexpr auto battery_ms         = u32(5000); // vbat (and vbg) sampled this often
constexpr auto idle_off_ms        = u32(5 * 60 * 1000);
constexpr auto idle_off_connected = u32(30 * 60 * 1000);
constexpr auto battery_off_mv     = u32(3300);
constexpr auto battery_off_ms     = u32(60 * 1000);
constexpr auto recharge_mv        = u32(4050);
constexpr auto recharge_ms        = u32(60 * 1000);
constexpr auto trickle_below_mv   = u32(3000);
constexpr auto full_mv            = u32(4202);
constexpr auto full_ldo5v_mv      = u32(4500);
constexpr auto full_checks        = u8(5);
constexpr auto charging_offset_mv = u32(100);
constexpr auto ldo5v_in_ms        = u32(100);
constexpr auto ldo5v_out_ms       = u32(240);
constexpr auto ldo5v_keep_ms      = u32(100);
constexpr auto rest_level_ms      = u32(1200);
constexpr auto slide_ms           = u32(50);
constexpr auto slide_stable_ms    = u32(200);

// the charger as every stock firmware of the free2 / free3: 4.202 V, end at 30 mA, 300 mA
constexpr auto charger = hw::ChargerConfig{.full_v = 8, .full_ma = 7, .ma = 14};

enum class Usb : u8 {
    Out,
    In,
    Keep, // LDO5V between the plug-out level and VBAT
};

constexpr auto wake_lines = noxx::to_array<gpio::Line>({
    CONFIG_KB_PIN_POWER,
    CONFIG_KB_PIN_K1,
    CONFIG_KB_PIN_K2,
#if CONFIG_KB_KEYS > 2
    CONFIG_KB_PIN_K3,
#endif
});
// the led chain's power switch stays driven off
constexpr auto keep_lines = noxx::to_array<gpio::Line>({
    CONFIG_AC636N_LED_CHAIN_POWER,
});

auto usb_state       = Usb::Out;
auto usb_cand        = Usb::Out;
auto usb_since       = u32(0);
auto charge          = u8(Charge::None);
auto full_count      = u8(0);
auto trickle         = false;
auto vbat_mv         = u32(0);
auto vbg_raw         = u32(0);
auto battery_at      = u32(0);
auto tick_at         = u32(0);
auto idle_ms         = u32(0);
auto low_ms          = u32(0);
auto low_recharge_ms = u32(0);
auto empty_shown     = false;
auto off_at          = u32(0); // a scheduled soft-off (0: none)
auto in_rest         = false;

// slide switch: PB7 (adc 9) on a divider fed by PB6; raw P 297, M 412, R 614 (stock bins)
#if CONFIG_KB_SLIDE
auto slide_at    = u32(0);
auto slide_raw_v = u16(0);
auto slide_pos   = u8(0xff);
auto slide_cand  = u8(0xff);
auto slide_since = u32(0);

auto slide_bin(const u32 raw) -> u8 {
    return raw <= 149 ? 0xff : raw <= 356 ? 0
                           : raw <= 513   ? 1
                           : raw <= 818   ? 2
                                          : 0xff;
}

auto slide_poll(const u32 now) -> void {
    if(now - slide_at < slide_ms) {
        return;
    }
    slide_at       = now;
    slide_raw_v    = adc::sample(CONFIG_KB_SLIDE_ADC, 1);
    const auto pos = slide_bin(slide_raw_v);
    if(pos != slide_cand) {
        slide_cand  = pos;
        slide_since = now;
        return;
    }
    if(pos == 0xff || pos == slide_pos || now - slide_since < slide_stable_ms) {
        return;
    }
    slide_pos = pos;
    print<"slide: {} (raw {}) at {} ms\n">(pos, slide_raw_v, now);
    if(ble_slot != pos) {
        ble_slot = pos;
        persist::changed(now);
    }
}
#endif

auto sample_battery(const u32 now) -> void {
    battery_at = now;
    vbg_raw    = adc::sample(adc::Pmu::Vbg, 4);
    vbat_mv    = adc::to_mv(adc::sample(adc::Pmu::Vbat, 4), vbg_raw) * 4;
}

auto ldo5v_mv() -> u32 {
    return adc::to_mv(adc::sample(adc::Pmu::Ldo5v, 4), vbg_raw) * 4;
}

auto charger_start() -> void {
    trickle    = vbat_mv <= trickle_below_mv;
    full_count = 0;
    hw::charger_start(trickle);
}

auto usb_in(const u32 now) -> void {
    print<"power: usb in at {} ms (vbat {} mv)\n">(now, vbat_mv);
    charger_start();
    charge          = Charge::Charging;
    low_recharge_ms = 0;
    // plugged in (or a boot with usb power): the level once, the keyboard stays on
    idle_ms = 0;
    level_show(now);
    usb::init();
}

auto usb_lost(const Usb to, const u32 now) -> void {
    print<"power: usb {} at {} ms\n">(to == Usb::Out ? "out" : "keep", now);
    hw::charger_stop();
    charge = Charge::None;
    if(to == Usb::Out) {
        usb::deinit();
        engine.release_all();
    }
    // unplugged in the usb rest: the soft-off it stood for
    if(in_rest) {
        off_now();
    }
}

auto usb_poll(const u32 now) -> void {
    const auto cand = hw::lvcmp() ? Usb::In : !hw::ldo5v() ? Usb::Out
                                                           : Usb::Keep;
    if(cand != usb_cand) {
        usb_cand  = cand;
        usb_since = now;
        return;
    }
    const auto need = cand == Usb::In ? ldo5v_in_ms : cand == Usb::Out ? ldo5v_out_ms
                                                                       : ldo5v_keep_ms;
    if(cand == usb_state || now - usb_since < need) {
        return;
    }
    const auto from = usb_state;
    usb_state       = cand;
    if(cand == Usb::In) {
        usb_in(now);
    } else if(from == Usb::In || cand == Usb::Out) {
        usb_lost(cand, now);
    }
}

auto charger_tick(const u32 dt) -> void {
    if(hw::charger_on()) {
        if(trickle && vbat_mv > trickle_below_mv) {
            trickle = false;
            hw::charger_set_trickle(false);
        }
        // the sdk's charge_full_detect()
        if(hw::charger_full_flag() && hw::lvcmp() && ldo5v_mv() > full_ldo5v_mv && vbat_mv + 100 >= full_mv) {
            full_count += 1;
            if(full_count >= full_checks) {
                print<"power: full at {} mv\n">(vbat_mv);
                hw::charger_stop();
                charge = Charge::Full;
            }
        } else {
            full_count = 0;
        }
        low_recharge_ms = 0;
        return;
    }
    // a top-up after "full"
    if(charge != Charge::Full || vbat_mv >= recharge_mv) {
        low_recharge_ms = 0;
        return;
    }
    low_recharge_ms += dt;
    if(low_recharge_ms >= recharge_ms) {
        low_recharge_ms = 0;
        print<"power: top-up at {} mv\n">(vbat_mv);
        charger_start();
    }
}

auto power_tick(const u32 now) -> void {
    const auto dt = now - tick_at;
    if(dt < tick_ms) {
        return;
    }
    tick_at = now;
    if(now - battery_at >= battery_ms) {
        sample_battery(now);
    }
    idle_ms += dt;
    // a connected host gets longer; with usb power the idle time ends in the usb rest
    const auto limit = host_connected() ? idle_off_connected : idle_off_ms;
    if(usb_power()) {
        low_ms = 0;
        charger_tick(dt);
        if(idle_ms >= limit) {
            rest_enter();
        }
        return;
    }
    low_ms = vbat_mv < battery_off_mv ? low_ms + dt : 0;
    if(idle_ms >= limit) {
        print<"power: idle off\n">();
        power_off(now);
    } else if(low_ms >= battery_off_ms && !empty_shown) {
        print<"power: battery empty ({} mv)\n">(vbat_mv);
        empty_shown = true;
        leds::shot(freex::LightsShot::BatteryEmpty, now);
        off_at = now + freex::lights_battery_empty_ms;
    }
}
} // namespace

auto init(const u32 now) -> void {
    hw::init();
    const auto boot = startup::boot_info();
    // uboot's trims (the flashed firmware); the ram run: untrimmed
    const auto trim = boot.uboot ? boot.trim : u16(0x00f);
    adc::set_vbg_trim(u8(trim >> 4 & 0x3f));
    hw::charger_init(charger, u8(trim & 0xf));
#if CONFIG_KB_SLIDE
    gpio::set(CONFIG_KB_PIN_SLIDE_SUPPLY, true);
    gpio::configure(CONFIG_KB_PIN_SLIDE_SUPPLY, gpio::Mode::Output);
    gpio::configure(CONFIG_KB_PIN_SLIDE, gpio::Mode::Analog);
#endif
    sample_battery(now);
    tick_at = now;
    print<"power: chip id {x}, efuse {08x} {08x}\n">(boot.chip_id, hw::efuse_page(0), hw::efuse_page(1));
    const auto w = hw::wake_reason();
    print<"power: trim {x} (uboot {}), vbg {} mv, vbat {} mv, wake src {x} pnd {x} sub {x}\n">(trim, boot.uboot, adc::vbg_mv(),
                                                                                               vbat_mv, w.src, w.pnd, w.sub);
}

auto tick(const u32 now) -> void {
    usb_poll(now);
#if CONFIG_KB_SLIDE
    slide_poll(now);
#endif
    power_tick(now);
    if(off_at != 0 && i32(now - off_at) >= 0) {
        off_at = 0;
        if(!power_off(now) && empty_shown) {
            empty_shown = false; // usb power came meanwhile
        }
    }
}

auto usb_power() -> bool {
    return usb_state != Usb::Out;
}

auto battery_mv() -> u16 {
    return u16(vbat_mv);
}

auto battery_pct() -> u8 {
    // rough li-ion curve (no load): 3.3 V = 0 %, 4.15 V = 100 %. while charging the terminal voltage
    // is above the open-circuit one: rough correction, and not 100 % before "full"
    constexpr auto mv       = noxx::to_array<u16>({3300, 3500, 3600, 3700, 3750, 3800, 3900, 4000, 4100, 4150});
    constexpr auto pc       = noxx::to_array<u8>({0, 5, 10, 25, 35, 45, 60, 75, 90, 100});
    const auto     charging = charge == Charge::Charging;
    auto           v        = vbat_mv;
    if(charging) {
        v = v > charging_offset_mv ? v - charging_offset_mv : 0;
    }
    if(v <= mv[0]) {
        return 0;
    }
    for(auto i = 1u; i < sizeof(mv) / sizeof(mv[0]); i += 1) {
        if(v < mv[i]) {
            return u8(pc[i - 1] + (pc[i] - pc[i - 1]) * (v - mv[i - 1]) / (mv[i] - mv[i - 1]));
        }
    }
    return charging ? 99 : 100;
}

auto charge_state() -> u8 {
    return charge;
}

auto flags() -> u8 {
    return u8((usb_power() ? 1 : 0) | (hw::charger_full_flag() ? 2 : 0) | (hw::charger_on() ? 4 : 0) | (in_rest ? 8 : 0));
}

auto slide_known() -> bool {
#if CONFIG_KB_SLIDE
    return slide_pos != 0xff;
#else
    return true;
#endif
}

auto slide_raw() -> u16 {
#if CONFIG_KB_SLIDE
    return slide_raw_v;
#else
    return 0;
#endif
}

auto activity() -> void {
    idle_ms = 0;
}

auto busy() -> bool {
    auto b = usb_cand != usb_state || off_at != 0;
#if CONFIG_KB_SLIDE
    b = b || (slide_cand != 0xff && slide_cand != slide_pos);
#endif
    return b;
}

auto wake_init(void (*handler)()) -> void {
    hw::wake_irq_enable(wake_lines.data, wake_lines.size() / sizeof(wake_lines[0]), handler);
}

auto rest() -> bool {
    return in_rest;
}

auto rest_enter() -> void {
    if(in_rest) {
        return;
    }
    print<"power: rest\n">();
    in_rest = true;
    keys_rest();
    engine.release_all();
    lights.set_hold(freex::LightsHold::None, 0);
}

auto rest_exit(const u32 now) -> void {
    in_rest = false;
    activity();
    leds::shot(freex::LightsShot::None, now);
    lights.show_profile(engine.profile, now);
}

auto level_show(const u32 now) -> void {
    leds::shot(freex::LightsShot::Battery, now);
    leds::shot_release_in(rest_level_ms, now);
}

auto power_off(const u32 /*now*/) -> bool {
    if(usb_power()) {
        return false;
    }
    off_now();
}

auto power_off_later(const u32 now) -> void {
    leds::shot(freex::LightsShot::PowerOff, now);
    off_at = now + freex::lights_power_off_ms;
}

auto off_now() -> void {
    print<"power: soft-off at {} ms\n">(now_ms());
    startup::mark_healthy();
    persist::flush();
    usb::deinit();
    leds::off();
    hw::soft_off(wake_lines.data, wake_lines.size() / sizeof(wake_lines[0]), keep_lines.data, keep_lines.size() / sizeof(keep_lines[0]));
}
} // namespace kb::power
