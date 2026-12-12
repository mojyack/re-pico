// the lights (freex/lights.hpp) on the led chain: m4 m3 m2 m1 (k3) k2 k1, g r b on the wire.
// the whole chain in every frame; the power goes off once everything has been dark for a while.
#include <noxx/array.hpp>

#include "../../src/soc/ac636n/hal/clock.hpp"
#include "../../src/soc/ac636n/hal/led-chain.hpp"
#include "keyboard.hpp"

namespace kb::leds {
namespace {
constexpr auto count           = usize(CONFIG_AC636N_LED_CHAIN_COUNT);
constexpr auto key_leds        = count - 4;
constexpr auto refresh_ms      = u32(1000); // the frame again while lit (a glitch does not stay)
constexpr auto power_resend_ms = u32(100);  // after power-up the frame on every tick (the first ones may be lost)
constexpr auto power_hold_ms   = u32(2000); // dark this long before the power goes off (blinking keeps it on)

static_assert(count >= 4 && count <= led_chain::max_leds);

using Frame = noxx::Array<freex::Rgb, count>;

constexpr auto mode_led(const usize n) -> usize {
    return 3 - n; // m(n + 1)
}

constexpr auto key_led(const usize n) -> usize {
    return count - 1 - n; // k(n + 1): the chain ends at k1
}

auto frame       = Frame(); // wanted
auto sent        = Frame();
auto raw         = Frame(); // test frame of the protocol
auto raw_mode    = false;
auto power       = false;
auto valid       = false; // sent is on the leds
auto lit_ms      = u32(0);
auto power_ms    = u32(0);
auto sent_ms     = u32(0);
auto release_at  = u32(0); // shot_release_in(): release the shot then (0: none)
auto battery_at  = u32(0); // the battery level taken then
auto battery_set = false;

auto dark(const Frame& f) -> bool {
    for(const auto& c : f.data) {
        if(c.lit()) {
            return false;
        }
    }
    return true;
}

auto same(const Frame& a, const Frame& b) -> bool {
    for(auto i = usize(0); i < count; i += 1) {
        if(a[i].r != b[i].r || a[i].g != b[i].g || a[i].b != b[i].b) {
            return false;
        }
    }
    return true;
}

auto send(const Frame& f) -> void {
    auto grb = noxx::Array<u8, count * 3>::uninit();
    for(auto i = usize(0); i < count; i += 1) {
        grb[i * 3 + 0] = f[i].g;
        grb[i * 3 + 1] = f[i].r;
        grb[i * 3 + 2] = f[i].b;
    }
    led_chain::send(grb.data, count);
}

auto output(const u32 now) -> void {
    const auto& f = raw_mode ? raw : frame;
    if(!dark(f)) {
        lit_ms = now;
        if(!power) {
            power    = true;
            valid    = false;
            power_ms = now;
        }
    } else if(!power) {
        return;
    } else if(now - lit_ms >= power_hold_ms) {
        led_chain::off();
        power = false;
        return;
    }
    if(valid && same(f, sent) && now - sent_ms < refresh_ms && now - power_ms >= power_resend_ms) {
        return;
    }
    send(f);
    sent    = f;
    valid   = true;
    sent_ms = now;
}

auto mode_frame(const u32 now) -> void {
    auto m = freex::ModeFrame();
    lights.frame(now, m);
    for(auto i = usize(0); i < 4; i += 1) {
        frame[mode_led(i)] = m[i];
    }
}
} // namespace

auto init() -> void {
    lights = freex::Lights(); // b and k: persist::init() afterwards
    lights.note_activity(now_ms());
}

auto tick(const u32 now) -> void {
    if(!battery_set || now - battery_at >= 1000) {
        battery_set        = true;
        battery_at         = now;
        lights.battery_pct = power::battery_pct();
    }
    lights.charge    = power::charge_state(); // the same values as freex::LightsCharge
    lights.rest      = power::rest();
    lights.momentary = engine.momentary_key >= 0;
    if(release_at != 0 && i32(now - release_at) >= 0) {
        release_at = 0;
        lights.release_shot(now);
    }
    if(!lights.profile_show) {
        lights.profile = engine.profile;
    }
    mode_frame(now);
    auto k = freex::KeyFrame();
    lights.keycaps(config.settings.lights[engine.profile & 3].data, config.settings.key_light_idle_s, now, k);
    for(auto i = usize(0); i < key_leds && i < freex::lights_keys; i += 1) {
        frame[key_led(i)] = k[i];
    }
    output(now);
}

auto powered() -> bool {
    return power;
}

auto shot(const u8 shot, const u32 now) -> void {
    release_at = 0;
    if(shot == freex::LightsShot::Battery) {
        lights.battery_pct = power::battery_pct();
    }
    lights.start_shot(shot, now);
}

auto shot_release_in(const u32 ms, const u32 now) -> void {
    release_at = now + ms;
    if(release_at == 0) {
        release_at = 1;
    }
}

auto download(const u8 kind) -> void {
    // shown at once: the caller may not come back to the tick
    const auto now  = now_ms();
    lights.download = kind;
    mode_frame(now);
    for(auto i = usize(0); i < key_leds; i += 1) {
        frame[key_led(i)] = {};
    }
    raw_mode = false;
    output(now);
}

auto off() -> void {
    raw_mode = false;
    if(power) {
        led_chain::off();
        power = false;
    }
}

auto request(noxx::SpanReader& payload, noxx::SpanWriter& out) -> u8 {
    const auto size = payload.buf.size;
    const auto data = payload.buf.data;
    if(size < 1) {
        return freex::Status::BadParameter;
    }
    switch(data[0]) {
    case freex::LedOp::Status:
        if(size != 1) {
            return freex::Status::BadParameter;
        }
        break;
    case freex::LedOp::Auto:
        if(size != 1) {
            return freex::Status::BadParameter;
        }
        raw_mode = false;
        break;
    case freex::LedOp::Raw:
        if(size != 1 + count * 3) {
            return freex::Status::BadParameter;
        }
        for(auto i = usize(0); i < count; i += 1) {
            raw[i] = {data[1 + i * 3], data[2 + i * 3], data[3 + i * 3]};
        }
        raw_mode = true;
        break;
    case freex::LedOp::Shot:
        if(size != 2 || data[1] == 0 || data[1] >= freex::LightsShot::Count) {
            return freex::Status::BadParameter;
        }
        raw_mode = false;
        shot(data[1], now_ms());
        lights.release_shot(now_ms()); // no keys held for it
        break;
    default:
        return freex::Status::BadParameter;
    }
    return out.append_obj<u8>(raw_mode ? 1 : 0) &&
                   out.append_obj<u8>(power ? 1 : 0) &&
                   out.append_obj<u8>(count) &&
                   out.append_obj<u32>(clock::lsb_hz()) &&
                   out.append_obj<u8>(lights.brightness) &&
                   out.append_obj<u8>(lights.key_brightness)
               ? freex::Status::Ok
               : freex::Status::BadParameter;
}
} // namespace kb::leds
