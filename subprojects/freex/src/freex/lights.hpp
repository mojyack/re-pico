// mode led patterns and keycap lights. the platform sets the state, reports events and asks for a
// frame on every led tick (10 ms); the frame is m1..m4 (the platform maps it to the chain).
#pragma once
#include <noxx/array.hpp>

namespace freex {
struct Rgb {
    u8 r = 0;
    u8 g = 0;
    u8 b = 0;

    auto lit() const -> bool {
        return (r | g | b) != 0;
    }
};

// one-shot patterns; a new one replaces the running one
struct LightsShot {
    enum : u8 {
        None,
        Connected,       // all four blue, one 150 ms flash
        Paired,          // all four green, 2 x 80 ms
        PowerOff,        // the full red bar fades out in 300 ms
        PowerOffRefused, // all four red: 200 ms dark, 2 x 100 ms (150 ms gap), 200 ms dark
        Battery,         // battery bar (fill, hold until released + 300 ms, fade); battery_pct at the start
        BatteryEmpty,    // m4 red heartbeat
        ConfigOk,        // all four white, 2 x 120 ms (150 ms gap), 250 ms dark
        ConfigBad,       // the same in red
        Count,
    };
};

// what the brightness mode adjusts (and shows)
struct LightsTarget {
    enum : u8 {
        Mode, // b: the mode leds white
        Keys, // k: the keycap lights white, the mode leds dark
    };
};

struct LightsHold {
    enum : u8 {
        None,
        PowerOff, // red bar
        Pairing,  // blue bar
    };
};

struct LightsCharge {
    enum : u8 {
        None,
        Charging,
        Full, // dark
    };
};

struct LightsDownload {
    enum : u8 {
        None,
        Requested, // steady purple
        Forced,    // purple blink
    };
};

constexpr auto lights_default_brightness     = u8(0x60);
constexpr auto lights_default_key_brightness = u8(161); // keycap lights (a brightness mode step; they look darker)
constexpr auto lights_steps                  = 16;      // brightness mode steps
constexpr auto lights_power_off_ms           = 300;     // LightsShot::PowerOff: soft-off after this
constexpr auto lights_battery_empty_ms       = 600;     // LightsShot::BatteryEmpty: the same
constexpr auto lights_shot_dark_ms           = 2000;    // after those two: dark until this long, then the normal display
constexpr auto lights_profile_blink_ms       = 150;     // on / off, 3 times
constexpr auto lights_hold_step_ms           = 750;     // hold progress: one more led every this long
constexpr auto lights_keys                   = 3;       // keycap lights k1..k3 (the free2 has no k3)
constexpr auto lights_key_idle_s             = u16(30); // keycap lights: dark after this long without a key (default)
constexpr auto lights_key_idle_never         = u16(0xffff);
constexpr auto lights_key_idle_fade_ms       = 1000; // the fade to dark at the idle timeout
constexpr auto lights_key_fade_max_ms        = 10000;

using ModeFrame = noxx::Array<Rgb, 4>;
using KeyFrame  = noxx::Array<Rgb, lights_keys>;

// one keycap light in one profile (config blob): idle colour while the key is up, press colour while
// it is down, then back to idle over fade_ms. all 0: off.
struct KeyLight {
    Rgb idle    = {};
    Rgb press   = {};
    u16 fade_ms = 0;
};

struct Lights {
    // state, set by the platform
    u8   brightness     = lights_default_brightness;     // b, 1..255: mode leds
    u8   key_brightness = lights_default_key_brightness; // k, 1..255: keycap lights
    bool rest           = false;                         // usb rest: only download mode and one-shots, keycaps dark
    u8   battery_pct    = 0;                             // 0..100
    u8   charge         = LightsCharge::None;
    u8   download       = LightsDownload::None;
    bool pairing_wait   = false;
    bool momentary      = false; // a momentary profile is held: the profile led at 1/4
    u8   profile        = 0;     // 0..3
    // hold progress (set_hold())
    u8  hold       = LightsHold::None;
    u32 hold_start = 0;
    // internal
    u8   shot          = LightsShot::None;
    u8   shot_pct      = 0;
    u32  shot_start    = 0;
    bool shot_released = false;
    u32  shot_release  = 0;
    bool profile_show  = false;
    u32  profile_start = 0;
    bool pairing_on    = false;
    u32  pairing_start = 0;
    bool bright_mode   = false;
    u8   bright_target = LightsTarget::Mode;
    u32  bright_edge   = 0; // start of the "end reached" flashes (0: none)
    // keycap lights (key())
    u8                            keys_down   = 0; // bit k
    u8                            keys_fading = 0;
    noxx::Array<u32, lights_keys> key_release = {};
    u32                           activity    = 0; // last key edge (any key, also the power button)

    auto start_shot(u8 shot, u32 now) -> void;
    // the keys that started the shot are released (LightsShot::Battery waits for it)
    auto release_shot(u32 now) -> void;
    auto show_profile(u8 profile, u32 now) -> void;
    // hold progress from start (ms); a call with the kind already shown changes nothing
    auto set_hold(u8 hold, u32 start) -> void;
    // brightness mode; starts with the target Mode
    auto set_bright_mode(bool on) -> void;
    auto set_bright_target(u8 target) -> void;
    // one step of the target's brightness darker (dir < 0) / brighter (dir > 0); returns false at the end
    // (then the end flashes, if flash_at_end); the end itself also flashes when reached
    auto bright_step(int dir, bool flash_at_end, u32 now) -> bool;
    // the frame at now: m1..m4; returns true while anything is lit
    auto frame(u32 now, ModeFrame& mode) -> bool;
    // keycap lights: a key went down / up (k1 = 0; the physical key, whatever the engine does with it)
    auto key(u8 key, bool down, u32 now) -> void;
    // any key activity (also the power button): wakes the keycap lights from the idle timeout
    auto note_activity(u32 now) -> void;
    // the keycap lights at now; cfg = the active profile's lights_keys records, idle_s = timeout (0:
    // default, lights_key_idle_never: never); returns true while any is lit
    auto keycaps(const KeyLight* cfg, u16 idle_s, u32 now, KeyFrame& out) -> bool;
    // a colour (full scale 0..255 per channel) at intensity x (0..4096) and the brightness b
    auto scale(Rgb colour, u32 x) const -> Rgb;

  private:
    auto all(ModeFrame& mode, Rgb c, u32 x) const -> void;
    auto shot_frame(u32 t, ModeFrame& mode) -> bool;
};
} // namespace freex
