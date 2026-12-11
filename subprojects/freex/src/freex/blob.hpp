// config blob: the binary form of the whole device configuration
//
// little endian. version 2 (version 1 is still accepted: no globals, no lights = all off):
//   header (16 bytes)
//     u32 magic "FXCF" | u16 version | u16 length (whole blob) | u32 crc-32 | u8 profiles | u8 keys |
//     u16 step count
//     crc-32 (crc.hpp) over the whole blob except the crc field itself (bytes 0-7, then 12-end).
//     profiles = engine_profiles, keys = engine_keys (also on the free2, whose k3 does not exist).
//   globals (16 bytes, version 2)
//     u16 keycap light idle timeout in s (0: default lights_key_idle_s, 0xffff: never) | 14 bytes 0
//   bindings, profile-major then key (52 bytes each)
//     action press | action tap | action double | action hold | u16 hold_ms | u16 double_ms (0: default)
//   keycap lights (version 2), profile-major then key (8 bytes each; lights.hpp KeyLight)
//     u8 idle r, g, b | u8 press r, g, b | u16 fade_ms (0..lights_key_fade_max_ms)
//   macro steps (16 bytes each), referenced by the macro actions
//     u8 op (MacroOp) | u8 0 | u16 delay_ms (Delay only, else 0) | action
//   action (12 bytes): u8 type (ActionType) + 11 parameter bytes, unused ones 0:
//     None        -
//     Key         u8 usage, u8 modifiers
//     Consumer    u16 usage (0..0xfff)
//     MouseButton u8 buttons (bits 0-4)
//     MouseMove   i8 dx, i8 dy, i8 wheel, i8 pan (wheel / pan -127..127), u8 interval_ms (0: once)
//     Profile     u8 op (ProfileOp), u8 index (Next: 0)
//     Absolute    u16 x, u16 y (0..32767), u8 buttons (bits 0-4)
//     Touch       u16 x, u16 y, u8 mode (TouchMode; Hold in a macro step)
//     Swipe       u16 x0, y0, x1, y1, u16 duration_ms, u8 steps
//     Macro       u16 first step, u16 step count (>= 1, inside the pool), u8 mode (MacroMode), u8 repeat
//   macro steps take Key, Consumer, MouseButton, MouseMove, Absolute and Touch (Delay: None).
//   the length must be exactly header + globals + bindings + lights + steps.
#pragma once
#include "engine.hpp"
#include "lights.hpp"

namespace freex {
constexpr auto blob_magic         = u32(0x46435846); // "FXCF"
constexpr auto blob_version       = u16(2);
constexpr auto blob_header_size   = 16;
constexpr auto blob_globals_size  = 16;
constexpr auto blob_light_size    = 8;
constexpr auto blob_lights_size   = engine_profiles * engine_keys * blob_light_size;
constexpr auto blob_action_size   = 12;
constexpr auto blob_binding_size  = Trigger::Count * blob_action_size + 4;
constexpr auto blob_step_size     = 4 + blob_action_size;
constexpr auto blob_bindings_size = engine_profiles * engine_keys * blob_binding_size;
// one 4 KiB flash sector minus the store record header (store.hpp)
constexpr auto blob_max_size  = 4096 - 16;
constexpr auto blob_max_steps = (blob_max_size - blob_header_size - blob_globals_size - blob_bindings_size - blob_lights_size) / blob_step_size;

static_assert(lights_keys == engine_keys, "one keycap light per engine key");

// what the blob holds besides the keymap
struct Settings {
    u16                                                              key_light_idle_s = 0; // 0: default, lights_key_idle_never
    noxx::Array<noxx::Array<KeyLight, engine_keys>, engine_profiles> lights           = {};
};

// why a blob was rejected (sent with Status::BadConfig)
struct BlobError {
    enum : u8 {
        None,
        Header,   // magic, version, profile / key count
        Length,   // length field vs. the data / the step count / the limit
        Crc,      // crc-32 mismatch
        Type,     // unknown action type, or a type not allowed here (macro step)
        Param,    // parameter out of range
        Reserved, // unused byte not 0
        Macro,    // macro step range outside the pool, or empty
        Op,       // macro step op / delay
    };
};

struct BlobResult {
    u8  error  = BlobError::None;
    u16 offset = 0; // of the first bad field
};

// validate the whole blob. keymap / steps / settings may be null (validation only); otherwise the blob
// is decoded into them (steps: room for blob_max_steps) and keymap->steps points to steps. keymap and
// steps go together; settings is independent. nothing is written unless the blob is valid.
auto blob_parse(noxx::Span<const u8> blob, Keymap* keymap, MacroStep* steps, Settings* settings, BlobResult* result) -> bool;
// encode keymap (and its step pool) and settings (null: all 0) in the current version. returns the size,
// 0 if it does not fit in buf or the step pool is too large. the result is not validated (blob_parse
// does that).
auto blob_build(const Keymap& keymap, const Settings* settings, noxx::Span<u8> buf) -> usize;
// the built-in keymap: k1 / k2 / k3 = a / b / c in every profile, no steps
auto blob_default_keymap(Keymap& keymap) -> void;
// the built-in settings: keycap lights off, idle timeout default
auto blob_default_settings(Settings& settings) -> void;
} // namespace freex
