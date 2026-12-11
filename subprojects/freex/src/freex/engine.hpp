// key engine: debounced key edges -> triggers (trigger.hpp) -> actions -> hid reports (hid.hpp)
//
// - the action that went down is remembered per key and trigger and is the one released, whatever
//   happened to the keymap or the profile in between.
// - a profile change (profile action, or set_profile()) releases every key that is still down except
//   the key that caused it; those keys stay silent until they are released.
// - momentary profile: the profile while the key is held, back to the previous one at its release.
// - timed actions (macro, touch tap, touch swipe) run in players, a small pool independent of the
//   keys (engine_players). no free player: the action is dropped (counted).
//   - macro once: plays repeat times (0 = 1), whatever the key does;
//   - macro while held: plays at least once, starts again while the trigger is still held, stops at
//     the end of a pass after the release;
//   - macro toggle: starts; the same macro started again (any key) stops it at once;
//   - stopping a macro releases whatever its steps still hold.
//   - touch tap: contact for engine_touch_tap_ms; swipe: contact moved from -> to in `steps`
//     moves over duration_ms, then lifted.
// - macro steps live in the keymap's step pool; a step is an action (key, consumer, mouse button,
//   mouse move (once), absolute, touch (contact)) with an op (down / up / tap) or a delay.
//   other action types in a step are skipped.
// - the keymap may only be replaced (or its step pool changed) after release_all().
#pragma once
#include <noxx/array.hpp>

#include "hid.hpp"
#include "trigger.hpp"

namespace freex {
constexpr auto engine_keys           = 3; // k1..k3 (the power button is not assignable)
constexpr auto engine_profiles       = 4;
constexpr auto engine_players        = 4;  // timed actions at once
constexpr auto engine_player_held    = 8;  // actions a macro may hold down at once
constexpr auto engine_steps_per_tick = 16; // macro steps run per tick at most (the rest in the next ticks)
constexpr auto engine_touch_tap_ms   = 50;

struct ActionType {
    enum : u8 {
        None,
        Key,         // usage (0: modifiers only) + modifiers, held while the trigger is held
        Consumer,    // 16-bit consumer usage, held
        MouseButton, // button mask, held
        MouseMove,   // dx, dy, wheel, pan; repeated every interval_ms while held (0: once)
        Profile,     // next / set / momentary
        Absolute,    // move to x, y, then buttons held (none: only the move)
        Touch,       // contact at x, y: while held, or a tap of engine_touch_tap_ms
        Swipe,       // contact from x0, y0 to x1, y1; plays once
        Macro,       // steps of the keymap's pool
        Count,
    };
};

struct ProfileOp {
    enum : u8 {
        Next,      // next profile (wraps)
        Set,       // profile index
        Momentary, // profile index while held
    };
};

struct TouchMode {
    enum : u8 {
        Hold, // contact while the trigger is held
        Tap,  // fixed duration
    };
};

struct MacroMode {
    enum : u8 {
        Once,
        WhileHeld,
        Toggle,
    };
};

struct Action {
    u8 type = ActionType::None;
    union {
        struct {
            u8 usage;
            u8 modifiers;
        } key;
        u16 consumer;
        u8  buttons;
        struct {
            i8 dx, dy, wheel, pan;
            u8 interval_ms;
        } move;
        struct {
            u8 op; // ProfileOp
            u8 index;
        } profile;
        struct {
            u16 x, y; // 0..hid_abs_max
            u8  buttons;
        } absolute;
        struct {
            u16 x, y;
            u8  mode; // TouchMode
        } touch;
        struct {
            u16 x0, y0, x1, y1;
            u16 duration_ms;
            u8  steps; // moves after the first contact (0: 1)
        } swipe;
        struct {
            u16 first; // index into Keymap::steps
            u16 count;
            u8  mode;   // MacroMode
            u8  repeat; // passes for Once (0: 1)
        } macro;
    } u = {};

    // field by field, only the types a macro may hold
    auto same(const Action& o) const -> bool;
};

struct MacroOp {
    enum : u8 {
        Down,
        Up,
        Tap,   // down, then up at once
        Delay, // delay_ms, no action
    };
};

struct MacroStep {
    u8     op       = MacroOp::Down;
    u16    delay_ms = 0;
    Action action   = {};
};

struct KeyBinding {
    noxx::Array<Action, Trigger::Count> actions   = {}; // press, tap, double, hold
    u16                                 hold_ms   = 0;  // 0: default
    u16                                 double_ms = 0;  // 0: default
};

struct Keymap {
    noxx::Array<noxx::Array<KeyBinding, engine_keys>, engine_profiles> keys       = {};
    const MacroStep*                                                   steps      = nullptr; // macro step pool
    u16                                                                step_count = 0;
};

struct EngineKey {
    KeyTrigger                          trigger   = {};
    TriggerConfig                       config    = {}; // of the profile the key went down in
    noxx::Array<Action, Trigger::Count> active    = {}; // what went down (type None: nothing)
    noxx::Array<u32, Trigger::Count>    repeat_at = {}; // next mouse-move repeat
};

struct Player {
    Action                                  action     = {}; // type None: free
    i8                                      key        = -1; // owner while held (while-held macro), -1: none
    u8                                      trigger    = 0;
    bool                                    released   = false; // the owner's trigger went up
    u16                                     step       = 0;     // macro: next step; swipe: moves done
    u8                                      passes     = 0;     // macro once: passes left after this one
    u32                                     next_at    = 0;
    u8                                      held_count = 0;
    noxx::Array<Action, engine_player_held> held       = {};
};

struct Engine {
    Hid*                                hid           = nullptr;
    const Keymap*                       keymap        = nullptr;
    u8                                  profile       = 0;  // active profile
    u8                                  base_profile  = 0;  // what a momentary profile returns to
    i8                                  momentary_key = -1; // key holding a momentary profile, -1: none
    u32                                 now           = 0;
    noxx::Array<EngineKey, engine_keys> keys          = {};
    noxx::Array<Player, engine_players> players       = {};
    u32                                 dropped       = 0; // timed actions without a free player, macro downs beyond the held list

    auto init(Hid& hid, const Keymap& keymap) -> void;
    // debounced key edge of key (0 = k1)
    auto key(u8 key, bool pressed, u32 now) -> void;
    // timeouts, repeats, players
    auto tick(u32 now) -> void;
    // a tick is needed soon (pending trigger timeout, a repeating action or a player)
    auto busy() const -> bool;
    // from outside (host slot change, config change): releases every key, stops every player; no callback
    auto set_profile(u8 profile) -> void;
    auto release_all() -> void;

  private:
    auto binding(u8 key) const -> const KeyBinding&;
    auto simple_edge(const Action& a, bool down) -> bool;
    auto player_stop(Player& p) -> void;
    auto player_start(const Action& a, i8 key, u8 trigger) -> Player*;
    auto player_run(Player& p) -> void;
    auto macro_step(Player& p, const MacroStep& s) -> void;
    auto macro_pass_end(Player& p) -> bool;
    auto macro_run(Player& p) -> void;
    auto swipe_run(Player& p) -> void;
    auto touch_tap_run(Player& p) -> void;
    auto macro_edge(u8 key, u8 trigger, const Action& a, bool down) -> void;
    auto profile_edge(u8 key, const Action& a, bool down) -> void;
    auto profile_switch(u8 profile, int keep_key) -> void;
    auto action_edge(u8 key, u8 trigger, bool down) -> void;
    auto key_release(u8 key) -> void;
};

namespace platform {
// the profile changed through a profile action (led display, storing it)
auto profile_changed(u8 profile) -> void;
} // namespace platform
} // namespace freex
