// intensities are q12 (4096 = full)
#include <noxx/array.hpp>

#include "lights.hpp"

namespace freex {
namespace {
constexpr auto one = u32(4096);

// x^2.2 at x = i / 32
constexpr auto gamma_tab = noxx::Array<u16, 33>{{0, 2, 9, 22, 42, 69, 103, 145, 194, 251, 317,
                                                 391, 473, 565, 665, 773, 891, 1019, 1155, 1301, 1456, 1621,
                                                 1796, 1981, 2175, 2380, 2594, 2819, 3053, 3298, 3554, 3820, 4096}};
// 0.5 - 0.5 cos(2 pi p) at p = i / 64 (the rising half)
constexpr auto rcos_tab = noxx::Array<u16, 33>{{0, 10, 39, 88, 156, 242, 345, 465, 600, 749, 910,
                                                1083, 1264, 1453, 1648, 1847, 2048, 2249, 2448, 2643, 2832, 3013,
                                                3186, 3347, 3496, 3631, 3751, 3854, 3940, 4008, 4057, 4086, 4096}};
// brightness mode: max(1, 255 (i / 16)^2.2), i = 1..16
constexpr auto steps = noxx::Array<u8, lights_steps>{{1, 3, 6, 12, 20, 29, 41, 55, 72, 91, 112, 135, 161, 190, 221, 255}};

constexpr auto white  = Rgb{255, 255, 255};
constexpr auto red    = Rgb{255, 0, 0};
constexpr auto green  = Rgb{0, 255, 0};
constexpr auto blue   = Rgb{0, 0, 255};
constexpr auto amber  = Rgb{255, 153, 0};
constexpr auto purple = Rgb{128, 0, 255};

auto interp(const u16* const tab, const u32 x) -> u32 {
    if(x >= one) {
        return tab[32];
    }
    const auto i = x >> 7;
    const auto f = x & 127;
    return tab[i] + ((u32(tab[i + 1] - tab[i]) * f) >> 7);
}

auto gamma(const u32 x) -> u32 {
    return interp(gamma_tab.data, x);
}

// raised cosine pulse, 0 at t = 0, full at period / 2
auto pulse(const u32 t, const u32 period) -> u32 {
    auto p = (t % period) * one / period;
    if(p > one / 2) {
        p = one - p;
    }
    return interp(rcos_tab.data, p * 2);
}

// fade out over ms (gamma), from full at t = 0
auto fade_out(const u32 t, const u32 ms) -> u32 {
    return t >= ms ? 0 : gamma(one - t * one / ms);
}

// two 80 ms flashes, 120 ms apart
auto two_flashes(const u32 t) -> bool {
    return t < 80 || (t >= 200 && t < 280);
}

auto scale_by(const Rgb c, u32 x, const u8 brightness) -> Rgb {
    if(x > one) {
        x = one;
    }
    // rounded up: a lit channel stays at 1 or more until x is 0, so fades and pulses take their whole
    // time also at a low brightness
    const auto k = x * brightness; // / (4096 * 255)
    const auto r = (c.r * k + one * 255 - 1) / (one * 255);
    const auto g = (c.g * k + one * 255 - 1) / (one * 255);
    const auto b = (c.b * k + one * 255 - 1) / (one * 255);
    return {u8(r), u8(g), u8(b)};
}

// percentage -> intensity 15 % + 85 % * fraction (fraction 0..25 of a 25 % step)
auto step_level(const u32 fraction) -> u32 {
    return 614 + 3482 * fraction / 25;
}

auto mix(const u8 from, const u8 to, const u32 x) -> u8 {
    // from at x = one, to at x = 0
    return u8((u32(to) * (one - x) + u32(from) * x + one / 2) / one);
}
} // namespace

auto Lights::scale(const Rgb colour, const u32 x) const -> Rgb {
    return scale_by(colour, x, brightness);
}

auto Lights::start_shot(const u8 kind, const u32 now) -> void {
    if(kind >= LightsShot::Count) {
        return;
    }
    shot          = kind;
    shot_start    = now;
    shot_pct      = battery_pct > 100 ? 100 : battery_pct;
    shot_released = false;
}

auto Lights::release_shot(const u32 now) -> void {
    if(!shot_released) {
        shot_released = true;
        shot_release  = now;
    }
}

auto Lights::show_profile(const u8 index, const u32 now) -> void {
    profile       = index;
    profile_show  = true;
    profile_start = now;
}

auto Lights::set_hold(const u8 kind, const u32 start) -> void {
    if(kind != hold) {
        hold       = kind;
        hold_start = start;
    }
}

auto Lights::set_bright_mode(const bool on) -> void {
    bright_mode   = on;
    bright_edge   = 0;
    bright_target = LightsTarget::Mode;
}

auto Lights::set_bright_target(const u8 target) -> void {
    bright_target = target;
    bright_edge   = 0;
}

auto Lights::bright_step(const int dir, const bool flash_at_end, const u32 now) -> bool {
    auto& b = bright_target == LightsTarget::Keys ? key_brightness : brightness;
    auto  i = 0;
    if(dir > 0) {
        while(i < lights_steps && steps[i] <= b) {
            i += 1;
        }
        if(i == lights_steps) {
            if(flash_at_end) {
                bright_edge = now | 1;
            }
            return false;
        }
    } else {
        i = lights_steps - 1;
        while(i >= 0 && steps[i] >= b) {
            i -= 1;
        }
        if(i < 0) {
            if(flash_at_end) {
                bright_edge = now | 1;
            }
            return false;
        }
    }
    b = steps[i];
    if(i == 0 || i == lights_steps - 1) {
        bright_edge = now | 1;
    }
    return true;
}

auto Lights::all(ModeFrame& mode, const Rgb c, const u32 x) const -> void {
    for(auto& m : mode.data) {
        m = scale(c, x);
    }
}

// returns false once the shot is over
auto Lights::shot_frame(const u32 t, ModeFrame& mode) -> bool {
    switch(shot) {
    case LightsShot::Connected:
        if(t >= 150) {
            return false;
        }
        all(mode, blue, one);
        return true;
    case LightsShot::ConfigOk:
    case LightsShot::ConfigBad:
        // 2 x 120 ms (150 ms gap), then 250 ms dark before what is below
        if(t >= 640) {
            return false;
        }
        if(t < 120 || (t >= 270 && t < 390)) {
            all(mode, shot == LightsShot::ConfigOk ? white : red, one);
        }
        return true;
    case LightsShot::PowerOffRefused:
        // after the red bar: dark first, then two longer flashes, dark again before what is below
        if(t >= 750) {
            return false;
        }
        if((t >= 200 && t < 300) || (t >= 450 && t < 550)) {
            all(mode, red, one);
        }
        return true;
    case LightsShot::Paired:
        if(t >= 280) {
            return false;
        }
        if(two_flashes(t)) {
            all(mode, green, one);
        }
        return true;
    case LightsShot::PowerOff:
        if(t >= lights_power_off_ms) {
            return t < lights_shot_dark_ms; // dark until the power goes off (if it does not: back)
        }
        all(mode, red, fade_out(t, lights_power_off_ms));
        return true;
    case LightsShot::BatteryEmpty: {
        if(t >= lights_battery_empty_ms) {
            return t < lights_shot_dark_ms;
        }
        // 100 ms + 200 ms fade, a second pulse at 70 % 300 ms later
        auto x = t < 100 ? one : fade_out(t - 100, 200);
        if(t >= 300) {
            const auto u = t - 300;
            const auto y = (u < 100 ? one : fade_out(u - 100, 200)) * 7 / 10;
            x            = x > y ? x : y;
        }
        mode[3] = scale(red, x);
        return true;
    }
    case LightsShot::Battery: {
        // the bar fills in 400 ms and stays until the keys are released; the fade starts 300 ms after the
        // release (or after the fill)
        auto out = one;
        if(shot_released) {
            const auto rel  = shot_release - shot_start;
            const auto fade = (rel > 400 ? rel : 400) + 300;
            if(t >= fade + 400) {
                return false;
            }
            out = t < fade ? one : fade_out(t - fade, 400);
        }
        const auto pct = u32(shot_pct);
        const auto n   = pct == 0 ? 1 : (pct + 24) / 25;
        const auto c   = pct >= 50 ? green : pct >= 25 ? amber
                                                       : red;
        for(auto i = u32(0); i < n; i += 1) {
            if(t * n < 400 * (i + 1)) {
                break;
            }
            const auto lvl = i + 1 == n ? step_level(pct - 25 * i) : one;
            mode[i]        = scale(c, out * lvl / one);
        }
        return true;
    }
    default:
        return false;
    }
}

auto Lights::frame(const u32 now, ModeFrame& mode) -> bool {
    mode = {};
    if(!pairing_wait) {
        pairing_on = false;
    } else if(!pairing_on) {
        pairing_on    = true;
        pairing_start = now;
    }
    if(download != LightsDownload::None) {
        if(download == LightsDownload::Requested || now % 500 < 250) {
            all(mode, purple, one);
        }
    } else if(bright_mode) {
        const auto t = now - (bright_edge & ~1u);
        if(bright_edge != 0 && t >= 280) {
            bright_edge = 0;
        }
        // two dips at the top / bottom step; the keycap target: the mode leds dark (keycaps())
        if(bright_target == LightsTarget::Mode && (bright_edge == 0 || !two_flashes(t))) {
            all(mode, white, one);
        }
    } else if(hold != LightsHold::None) {
        auto n = (now - hold_start) / lights_hold_step_ms;
        n      = n > 4 ? 4 : n;
        for(auto i = u32(0); i < n; i += 1) {
            mode[i] = scale(hold == LightsHold::Pairing ? blue : red, one);
        }
    } else if(shot != LightsShot::None && shot_frame(now - shot_start, mode)) {
        // shown
    } else if(rest) {
        shot = LightsShot::None;
    } else {
        shot = LightsShot::None;
        if(profile_show && now - profile_start >= 6 * lights_profile_blink_ms) {
            profile_show = false;
        }
        const auto p = profile & 3;
        if(profile_show) {
            if((now - profile_start) % (2 * lights_profile_blink_ms) < lights_profile_blink_ms) {
                mode[p] = scale(white, one);
            }
        } else if(momentary) {
            mode[p] = scale(white, one / 4);
        } else if(pairing_on) {
            if((now - pairing_start) % 1000 < 500) {
                all(mode, blue, one);
            }
        } else if(charge == LightsCharge::Charging) {
            const auto pct = u32(battery_pct > 100 ? 100 : battery_pct);
            const auto lit = pct / 25 > 4 ? 4 : pct / 25;
            for(auto i = u32(0); i < lit; i += 1) {
                mode[i] = scale(green, one);
            }
            if(lit < 4) {
                const auto peak = step_level(pct - 25 * lit);
                mode[lit]       = scale(green, peak * gamma(pulse(now, 2000)) / one);
            }
        }
    }
    for(const auto& m : mode.data) {
        if(m.lit()) {
            return true;
        }
    }
    return false;
}

auto Lights::note_activity(const u32 now) -> void {
    activity = now;
}

auto Lights::key(const u8 index, const bool down, const u32 now) -> void {
    if(index >= lights_keys) {
        return;
    }
    const auto bit = u8(1u << index);
    if(down) {
        keys_down |= bit;
        keys_fading &= u8(~bit);
    } else if(keys_down & bit) {
        keys_down &= u8(~bit);
        keys_fading |= bit;
        key_release[index] = now;
    }
    activity = now;
}

auto Lights::keycaps(const KeyLight* const cfg, const u16 idle_s, const u32 now, KeyFrame& out) -> bool {
    out = {};
    // over all: dark in the download mode, fading with the power-off bar, dark after it
    auto level = one;
    if(download != LightsDownload::None || rest) {
        return false;
    }
    if(bright_mode) {
        // what is adjusted is lit: the keycaps white at k (with the end dips), else dark
        const auto t = now - (bright_edge & ~1u);
        if(bright_target != LightsTarget::Keys || (bright_edge != 0 && t < 280 && two_flashes(t))) {
            return false;
        }
        for(auto& o : out.data) {
            o = scale_by(white, one, key_brightness);
        }
        return true;
    }
    if(shot == LightsShot::PowerOff || shot == LightsShot::BatteryEmpty) {
        level = fade_out(now - shot_start, lights_power_off_ms);
    }
    // idle timeout (a held key is activity; with or without usb power)
    if(keys_down != 0) {
        activity = now;
    }
    if(idle_s != lights_key_idle_never) {
        const auto idle_ms = u32(idle_s == 0 ? lights_key_idle_s : idle_s) * 1000u;
        const auto t       = now - activity;
        if(t >= idle_ms) {
            const auto x = fade_out(t - idle_ms, lights_key_idle_fade_ms);
            level        = level < x ? level : x;
        }
    }
    auto lit = false;
    for(auto k = 0; k < lights_keys; k += 1) {
        const auto& c   = cfg[k];
        const auto  bit = u8(1u << k);
        auto        rgb = c.idle;
        if(keys_down & bit) {
            rgb = c.press;
        } else if(keys_fading & bit) {
            const auto t = now - key_release[k];
            if(t >= c.fade_ms) {
                keys_fading &= u8(~bit);
            } else {
                const auto x = fade_out(t, c.fade_ms);
                rgb          = {mix(c.press.r, c.idle.r, x), mix(c.press.g, c.idle.g, x), mix(c.press.b, c.idle.b, x)};
            }
        }
        if(level == 0 || !rgb.lit()) {
            continue;
        }
        out[k] = scale_by(rgb, level, key_brightness);
        lit    = true;
    }
    return lit;
}
} // namespace freex
