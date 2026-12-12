// the key scan: debounce, power button gestures, the brightness mode, the key engine
//
// power button gestures: keys pressed while the power button is down, and every key in the
// brightness mode, are taken here and never reach the key engine (nor their release)
// - power click: next profile
// - power held 3 s, released: soft-off (refused with usb power)
// - power + k1 released before 3 s: brightness mode (k1 darker, k2 brighter, power: mode leds <->
//   keycap lights, ends after 3 s without a key); held 3 s: ble pairing (P6)
// - power + k2: the battery level
// in the usb rest a key press shows the battery level, a press while it shows wakes the keyboard; neither
// press nor its release goes on
#include <noxx/array.hpp>

#include "../../src/soc/ac636n/hal/gpio.hpp"
#include "keyboard.hpp"

namespace kb {
namespace {
constexpr auto power_off_hold_ms = u32(3000);
constexpr auto bright_idle_ms    = u32(3000); // the brightness mode ends after this long without a key
constexpr auto bright_repeat_ms  = u32(400);  // auto-repeat: first after this, then every bright_rate_ms
constexpr auto bright_rate_ms    = u32(150);

constexpr auto pins = noxx::to_array<gpio::Line>({
    CONFIG_KB_PIN_POWER,
    CONFIG_KB_PIN_K1,
    CONFIG_KB_PIN_K2,
#if CONFIG_KB_KEYS > 2
    CONFIG_KB_PIN_K3,
#endif
});
constexpr auto pin_count = sizeof(pins) / sizeof(pins[0]);

auto key_bit(const u8 key) -> u8 {
    return u8(KeyBit::K1 << key);
}

auto state           = u8(0); // debounced KeyBit
auto last_raw        = u8(0); // the last sample
auto captured        = u8(0); // engine keys (bit k) taken by a gesture, until released
auto power_combo     = u8(0); // engine keys pressed while the power button is down
auto power_done      = false; // the current power press has done its gesture
auto power_down_ms   = u32(0);
auto bright_mode     = false;
auto bright_last_ms  = u32(0);
auto bright_next_ms  = u32(0); // next auto-repeat step (0: none)
auto battery_keys    = false;  // the battery display waits for power and k2 to be released
auto momentary_shown = false;  // a momentary profile was active at the last profile change
auto rest_keys       = u8(0);  // keys pressed in the rest (and the waking press): ignored until released
auto rest_level      = false;  // the level shown by a key in the rest: released once rest_keys are all up

auto bright_end(const u32 now) -> void {
    bright_mode = false;
    lights.set_bright_mode(false);
    persist::changed(now);
}

auto power_edge(const bool down, const u32 now) -> void {
    if(down) {
        power_down_ms = now;
        power_combo   = 0;
        power_done    = false;
        if(bright_mode) {
            // a power press in the brightness mode only switches the target
            power_done = true;
            lights.set_bright_target(lights.bright_target == freex::LightsTarget::Mode ? freex::LightsTarget::Keys : freex::LightsTarget::Mode);
            bright_last_ms = now;
        }
        return;
    }
    lights.set_hold(freex::LightsHold::None, now);
    if(power_done) {
        return;
    }
    if(power_combo & 1) {
        // power + k1 released before the pairing: brightness mode; keys still held stay captured
        bright_mode    = true;
        bright_last_ms = now;
        bright_next_ms = 0;
        lights.set_bright_mode(true);
    } else if(power_combo != 0) {
        // another combination: nothing
    } else if(now - power_down_ms >= power_off_hold_ms) {
        if(power::usb_power()) {
            leds::shot(freex::LightsShot::PowerOffRefused, now);
        } else {
            power::power_off_later(now);
        }
    } else {
        engine.set_profile(u8((engine.base_profile + 1) % freex::engine_profiles));
        freex::platform::profile_changed(engine.profile);
    }
}

// power button held: progress bars, pairing at 3 s (power + k1)
auto power_tick(const u32 now) -> void {
    if(battery_keys && !(state & (KeyBit::Power | key_bit(1)))) {
        battery_keys = false;
        lights.release_shot(now);
    }
    if(!(state & KeyBit::Power)) {
        return;
    }
    auto hold = u8(freex::LightsHold::None);
    if(!power_done && (power_combo & 1) && (state & key_bit(0))) {
        if(now - power_down_ms >= power_off_hold_ms) {
            power_done = true;
            bt::pair();
        } else {
            hold = freex::LightsHold::Pairing;
        }
    } else if(!power_done && power_combo == 0) {
        hold = freex::LightsHold::PowerOff; // the bar stays full until the release
    }
    lights.set_hold(hold, power_down_ms);
}

auto bright_step(const u8 key, const bool flash_at_end, const u32 now) -> void {
    if(key <= 1) {
        lights.bright_step(key == 0 ? -1 : 1, flash_at_end, now);
    }
}

// an engine key changed
auto engine_key_edge(const u8 key, const bool down, const u32 now) -> void {
    const auto bit = u8(1 << key);
    if(!down) {
        if(captured & bit) {
            captured &= u8(~bit);
        } else {
            engine.key(key, false, now);
        }
        return;
    }
    if(bright_mode) {
        captured |= bit;
        bright_last_ms = now;
        bright_next_ms = now + bright_repeat_ms;
        bright_step(key, true, now);
    } else if(state & KeyBit::Power) {
        captured |= bit;
        power_combo |= bit;
        // power + k2 (without k1): battery level
        if(key == 1 && !(power_combo & 1) && !power_done) {
            power_done   = true;
            battery_keys = true;
            leds::shot(freex::LightsShot::Battery, now);
        }
    } else {
        engine.key(key, true, now);
    }
}

// the key edges of this scan that go on to the gestures and the engine
auto rest_filter(const u8 changed, const u32 now) -> u8 {
    auto ignore = rest_keys;
    if(power::rest()) {
        const auto pressed = u8(changed & state);
        if(pressed != 0) {
            rest_keys |= pressed;
            ignore |= pressed;
            if(lights.shot == freex::LightsShot::Battery) {
                rest_level = false;
                power::rest_exit(now);
            } else {
                leds::shot(freex::LightsShot::Battery, now);
                rest_level = true;
            }
        }
    }
    rest_keys &= state;
    if(rest_level && rest_keys == 0) {
        rest_level = false;
        leds::shot_release_in(1200, now);
    }
    return u8(changed & ~ignore);
}

auto bright_tick(const u32 now) -> void {
    if(!bright_mode) {
        return;
    }
    const auto held = u8(captured & (state >> 1) & 3); // k1 / k2 held in the mode
    if(held != 0) {
        bright_last_ms = now;
        if(bright_next_ms != 0 && i32(now - bright_next_ms) >= 0) {
            bright_next_ms = now + bright_rate_ms;
            bright_step(held & 1 ? 0 : 1, false, now);
        }
    } else if(state & KeyBit::Power) {
        bright_last_ms = now; // the power button held (a target switch): not idle
    } else if(now - bright_last_ms >= bright_idle_ms) {
        bright_end(now);
    }
}
} // namespace

auto keys_init() -> void {
    for(const auto& pin : pins.data) {
        gpio::configure(pin, gpio::Pull::Up);
        gpio::configure(pin, gpio::Mode::Input);
    }
}

auto keys_scan(const u32 now) -> void {
    auto raw = u8(0);
    for(auto i = usize(0); i < pin_count; i += 1) {
        if(!gpio::get(pins[i])) {
            raw |= u8(1 << i);
        }
    }
    // a key is taken when two samples in a row agree
    const auto stable  = u8(~(raw ^ last_raw));
    const auto next    = u8((state & ~stable) | (raw & stable));
    const auto changed = u8(next ^ state);
    state              = next;
    last_raw           = raw;
    if(changed != 0) {
        lights.note_activity(now);
        power::activity();
    }
    const auto edges = power::rest() || rest_keys != 0 ? rest_filter(changed, now) : changed;
    if(edges & KeyBit::Power) {
        power_edge(state & KeyBit::Power, now);
    }
    for(auto key = u8(0); key < CONFIG_KB_KEYS; key += 1) {
        if(edges & key_bit(key)) {
            const auto down = (state & key_bit(key)) != 0;
            lights.key(key, down, now);
            engine_key_edge(key, down, now);
        }
    }
    bright_tick(now);
    if(!power::rest() && !(rest_keys & KeyBit::Power)) {
        power_tick(now);
    }
    if(engine.momentary_key < 0) {
        momentary_shown = false;
    }
}

auto keys_state() -> u8 {
    return state;
}

auto keys_busy() -> bool {
    return state != 0 || last_raw != 0 || captured != 0 || bright_mode;
}

auto keys_rest() -> void {
    if(bright_mode) {
        bright_end(now_ms());
    }
    // the gesture of a power press in progress is over
    power_done = true;
}
} // namespace kb

namespace freex::platform {
auto profile_changed(const u8 profile) -> void {
    // a momentary profile (pressed / released) is shown dimmed while held, not blinked
    const auto momentary = kb::engine.momentary_key >= 0;
    if(!momentary && !kb::momentary_shown) {
        kb::lights.show_profile(profile, kb::now_ms());
    }
    kb::momentary_shown = momentary;
    kb::host_profile_note();
}
} // namespace freex::platform
