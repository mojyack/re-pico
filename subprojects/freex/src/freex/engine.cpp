#include "engine.hpp"

namespace freex {
namespace {
auto make_config(const KeyBinding& b) -> TriggerConfig {
    auto config = TriggerConfig{
        .slots     = 0,
        .hold_ms   = b.hold_ms != 0 ? b.hold_ms : trigger_hold_ms_default,
        .double_ms = b.double_ms != 0 ? b.double_ms : trigger_double_ms_default,
    };
    for(auto t = 0; t < Trigger::Count; t += 1) {
        if(b.actions[t].type != ActionType::None) {
            config.slots |= trigger_bit(t);
        }
    }
    return config;
}

// wrap-safe "now is at or after t"
auto reached(const u32 now, const u32 t) -> bool {
    return i32(now - t) >= 0;
}

// an action that holds something between its down and its up
auto holds(const Action& a) -> bool {
    switch(a.type) {
    case ActionType::Key:
    case ActionType::Consumer:
    case ActionType::MouseButton:
    case ActionType::Touch:
        return true;
    case ActionType::Absolute:
        return a.u.absolute.buttons != 0;
    default:
        return false;
    }
}

auto lerp(const u16 from, const u16 to, const u32 i, const u32 n) -> u16 {
    return u16(i32(from) + (i32(to) - i32(from)) * i32(i) / i32(n));
}
} // namespace

auto Action::same(const Action& o) const -> bool {
    if(type != o.type) {
        return false;
    }
    switch(type) {
    case ActionType::Key:
        return u.key.usage == o.u.key.usage && u.key.modifiers == o.u.key.modifiers;
    case ActionType::Consumer:
        return u.consumer == o.u.consumer;
    case ActionType::MouseButton:
        return u.buttons == o.u.buttons;
    case ActionType::Absolute:
        return u.absolute.x == o.u.absolute.x && u.absolute.y == o.u.absolute.y && u.absolute.buttons == o.u.absolute.buttons;
    case ActionType::Touch:
        return u.touch.x == o.u.touch.x && u.touch.y == o.u.touch.y && u.touch.mode == o.u.touch.mode;
    case ActionType::Macro:
        return u.macro.first == o.u.macro.first && u.macro.count == o.u.macro.count && u.macro.mode == o.u.macro.mode;
    default:
        return false; // not compared (never held by a macro)
    }
}

auto Engine::binding(const u8 key) const -> const KeyBinding& {
    return keymap->keys[profile][key];
}

// simple actions: one edge, no state of their own (also the macro steps)
// returns false if the action type is not a simple one
auto Engine::simple_edge(const Action& a, const bool down) -> bool {
    switch(a.type) {
    case ActionType::Key:
        hid->key(a.u.key.usage, a.u.key.modifiers, down);
        return true;
    case ActionType::Consumer:
        hid->consumer(a.u.consumer, down);
        return true;
    case ActionType::MouseButton:
        hid->buttons(a.u.buttons, down);
        return true;
    case ActionType::MouseMove:
        if(down) {
            hid->move(a.u.move.dx, a.u.move.dy, a.u.move.wheel, a.u.move.pan);
        }
        return true;
    case ActionType::Absolute:
        if(down) {
            hid->abs_move(a.u.absolute.x, a.u.absolute.y);
        }
        if(a.u.absolute.buttons != 0) {
            hid->abs_buttons(a.u.absolute.buttons, down);
        }
        return true;
    case ActionType::Touch:
        hid->touch(down, a.u.touch.x, a.u.touch.y);
        return true;
    default:
        return false;
    }
}

// players

auto Engine::player_stop(Player& p) -> void {
    if(p.action.type == ActionType::Swipe && p.step != 0) {
        hid->touch(false, 0, 0); // lift where it is
    }
    // release in reverse order of the downs
    while(p.held_count != 0) {
        p.held_count -= 1;
        simple_edge(p.held[p.held_count], false);
    }
    p.action.type = ActionType::None;
}

auto Engine::player_start(const Action& a, const i8 key, const u8 trigger) -> Player* {
    for(auto& p : players.data) {
        if(p.action.type == ActionType::None) {
            p         = Player();
            p.action  = a;
            p.key     = key;
            p.trigger = trigger;
            p.next_at = now;
            return &p;
        }
    }
    dropped += 1;
    return nullptr;
}

auto Engine::macro_step(Player& p, const MacroStep& s) -> void {
    const auto& a = s.action;
    switch(s.op) {
    case MacroOp::Down:
        if(holds(a)) {
            if(p.held_count == engine_player_held) {
                dropped += 1;
                return;
            }
            p.held[p.held_count] = a;
            p.held_count += 1;
        }
        simple_edge(a, true);
        break;
    case MacroOp::Up:
        // only what this macro holds; the newest matching down
        for(auto i = int(p.held_count) - 1; i >= 0; i -= 1) {
            if(p.held[i].same(a)) {
                for(auto j = i; j + 1 < p.held_count; j += 1) {
                    p.held[j] = p.held[j + 1];
                }
                p.held_count -= 1;
                simple_edge(a, false);
                break;
            }
        }
        break;
    case MacroOp::Tap:
        if(simple_edge(a, true)) {
            simple_edge(a, false);
        }
        break;
    case MacroOp::Delay:
        p.next_at = now + s.delay_ms;
        break;
    }
}

// a pass ended: start the next one or stop
auto Engine::macro_pass_end(Player& p) -> bool {
    switch(p.action.u.macro.mode) {
    case MacroMode::Once:
        if(p.passes == 0) {
            return false;
        }
        p.passes -= 1;
        break;
    case MacroMode::WhileHeld:
        if(p.released) {
            return false;
        }
        break;
    case MacroMode::Toggle:
        break;
    }
    p.step = 0;
    // the next pass starts in the next tick at the earliest: a macro without delays cannot hang the loop
    if(reached(now, p.next_at)) {
        p.next_at = now + 1;
    }
    return true;
}

auto Engine::macro_run(Player& p) -> void {
    const auto first = u32(p.action.u.macro.first);
    const auto count = u32(p.action.u.macro.count);
    if(keymap->steps == nullptr || first + count > keymap->step_count) {
        player_stop(p);
        return;
    }
    for(auto n = 0; n < engine_steps_per_tick; n += 1) {
        if(!reached(now, p.next_at)) {
            return;
        }
        if(p.step >= count) {
            if(!macro_pass_end(p)) {
                player_stop(p);
            }
            return;
        }
        macro_step(p, keymap->steps[first + p.step]);
        p.step += 1;
    }
}

auto Engine::swipe_run(Player& p) -> void {
    const auto& s     = p.action.u.swipe;
    const auto  steps = u32(s.steps != 0 ? s.steps : 1);
    if(!reached(now, p.next_at)) {
        return;
    }
    if(p.step == 0) {
        hid->touch(true, s.x0, s.y0);
    } else {
        hid->touch_move(lerp(s.x0, s.x1, p.step, steps), lerp(s.y0, s.y1, p.step, steps));
        if(p.step == steps) {
            player_stop(p);
            return;
        }
    }
    p.step += 1;
    p.next_at = now + s.duration_ms / steps;
}

auto Engine::touch_tap_run(Player& p) -> void {
    if(p.step == 0) {
        hid->touch(true, p.action.u.touch.x, p.action.u.touch.y);
        p.held[0]    = p.action; // released by player_stop
        p.held_count = 1;
        p.step       = 1;
        p.next_at    = now + engine_touch_tap_ms;
    } else if(reached(now, p.next_at)) {
        player_stop(p);
    }
}

auto Engine::player_run(Player& p) -> void {
    switch(p.action.type) {
    case ActionType::Macro:
        macro_run(p);
        break;
    case ActionType::Swipe:
        swipe_run(p);
        break;
    case ActionType::Touch:
        touch_tap_run(p);
        break;
    default:
        break;
    }
}

auto Engine::macro_edge(const u8 key, const u8 trigger, const Action& a, const bool down) -> void {
    if(!down) {
        // a while-held macro of this trigger finishes its pass and stops
        for(auto& p : players.data) {
            if(p.action.type == ActionType::Macro && p.key == i8(key) && p.trigger == trigger) {
                p.released = true;
                p.key      = -1;
            }
        }
        return;
    }
    if(a.u.macro.mode == MacroMode::Toggle) {
        for(auto& p : players.data) {
            if(p.action.type == ActionType::Macro && p.action.same(a)) {
                player_stop(p);
                return;
            }
        }
    }
    const auto owned = a.u.macro.mode == MacroMode::WhileHeld;
    if(const auto p = player_start(a, owned ? i8(key) : i8(-1), trigger); p != nullptr) {
        p->passes = a.u.macro.repeat > 1 ? u8(a.u.macro.repeat - 1) : u8(0);
        player_run(*p);
    }
}

// actions of the keys

auto Engine::profile_edge(const u8 key, const Action& a, const bool down) -> void {
    switch(a.u.profile.op) {
    case ProfileOp::Next:
        if(down) {
            base_profile  = u8((profile + 1) % engine_profiles);
            momentary_key = -1;
            profile_switch(base_profile, key);
        }
        break;
    case ProfileOp::Set:
        if(down && a.u.profile.index < engine_profiles) {
            base_profile  = a.u.profile.index;
            momentary_key = -1;
            profile_switch(base_profile, key);
        }
        break;
    case ProfileOp::Momentary:
        if(down && a.u.profile.index < engine_profiles) {
            momentary_key = i8(key);
            profile_switch(a.u.profile.index, key);
        } else if(!down && momentary_key == key) {
            momentary_key = -1;
            profile_switch(base_profile, key);
        }
        break;
    }
}

auto Engine::action_edge(const u8 key, const u8 trigger, const bool down) -> void {
    auto& k = keys[key];
    auto& a = k.active[trigger];
    if(down) {
        a = binding(key).actions[trigger];
    } else if(a.type == ActionType::None) {
        return; // released by a profile change already
    }
    switch(a.type) {
    case ActionType::MouseMove:
        if(down) {
            simple_edge(a, true);
            k.repeat_at[trigger] = now + a.u.move.interval_ms;
        }
        break;
    case ActionType::Touch:
        if(a.u.touch.mode == TouchMode::Tap) {
            if(down) {
                if(const auto p = player_start(a, -1, trigger); p != nullptr) {
                    player_run(*p);
                }
            }
        } else {
            simple_edge(a, down);
        }
        break;
    case ActionType::Swipe:
        if(down) {
            if(const auto p = player_start(a, -1, trigger); p != nullptr) {
                player_run(*p);
            }
        }
        break;
    case ActionType::Macro:
        macro_edge(key, trigger, a, down);
        break;
    case ActionType::Profile:
        profile_edge(key, a, down);
        break;
    default:
        simple_edge(a, down);
        break;
    }
    if(!down) {
        a.type = ActionType::None;
    }
}

// release what the key holds and forget its trigger state
auto Engine::key_release(const u8 key) -> void {
    auto& k = keys[key];
    for(auto t = u8(0); t < Trigger::Count; t += 1) {
        if(k.active[t].type != ActionType::None) {
            action_edge(key, t, false);
        }
    }
    k.trigger.cancel();
}

auto Engine::profile_switch(const u8 next, const int keep_key) -> void {
    if(next == profile) {
        return;
    }
    for(auto key = u8(0); key < engine_keys; key += 1) {
        if(key != keep_key) {
            key_release(key);
        }
    }
    profile = next;
    platform::profile_changed(next);
}

// interface

auto Engine::init(Hid& hid, const Keymap& keymap) -> void {
    *this        = Engine();
    this->hid    = &hid;
    this->keymap = &keymap;
}

auto Engine::key(const u8 key, const bool pressed, const u32 now) -> void {
    if(key >= engine_keys) {
        return;
    }
    tick(now);
    auto& k = keys[key];
    // the timing of a key press comes from the profile it starts in
    if(pressed && k.trigger.state == KeyTrigger::State::Idle) {
        k.config = make_config(binding(key));
    }
    k.trigger.key(k.config, pressed, now, [this, key](const u8 trigger, const bool down) { action_edge(key, trigger, down); });
}

auto Engine::tick(const u32 now) -> void {
    this->now = now;
    for(auto key = u8(0); key < engine_keys; key += 1) {
        auto& k = keys[key];
        k.trigger.tick(k.config, now, [this, key](const u8 trigger, const bool down) { action_edge(key, trigger, down); });
        for(auto t = 0; t < Trigger::Count; t += 1) {
            const auto& a = k.active[t];
            if(a.type != ActionType::MouseMove || a.u.move.interval_ms == 0) {
                continue;
            }
            // catch up at most once: a late tick does not burst
            if(reached(now, k.repeat_at[t])) {
                simple_edge(a, true);
                k.repeat_at[t] = now + a.u.move.interval_ms;
            }
        }
    }
    for(auto& p : players.data) {
        if(p.action.type != ActionType::None) {
            player_run(p);
        }
    }
}

auto Engine::busy() const -> bool {
    for(const auto& k : keys.data) {
        if(k.trigger.busy()) {
            return true;
        }
        for(const auto& a : k.active.data) {
            if(a.type == ActionType::MouseMove && a.u.move.interval_ms != 0) {
                return true;
            }
        }
    }
    for(const auto& p : players.data) {
        if(p.action.type != ActionType::None) {
            return true;
        }
    }
    return false;
}

auto Engine::release_all() -> void {
    for(auto key = u8(0); key < engine_keys; key += 1) {
        key_release(key);
    }
    for(auto& p : players.data) {
        if(p.action.type != ActionType::None) {
            player_stop(p);
        }
    }
    momentary_key = -1;
}

auto Engine::set_profile(const u8 next) -> void {
    if(next >= engine_profiles) {
        return;
    }
    release_all();
    profile      = next;
    base_profile = next;
}
} // namespace freex
