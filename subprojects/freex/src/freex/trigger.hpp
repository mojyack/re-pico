// per-key trigger resolution: press / tap / double tap / hold
//
// - press: follows the key in real time (down on press, up on release), always, with no delay.
// - tap / double / hold (any of them set): the key is resolved first:
//   - held for hold_ms with hold set -> hold down; hold up at the release;
//   - released earlier (or held longer without hold set):
//     - double set: a second press within double_ms after the release -> double down, up at its release;
//       otherwise, when double_ms has passed: tap;
//     - no double set: tap at once.
//   - tap is sent as down + up directly after each other.
// time is in ms from any free-running counter (wraps); tick() fires the timeouts.
// emit is called as emit(Trigger, bool down).
#pragma once
#include <noxx/int.hpp>

namespace freex {
struct Trigger {
    enum : u8 {
        Press,
        Tap,
        Double,
        Hold,
        Count,
    };
};

constexpr auto trigger_bit(const u8 trigger) -> u8 {
    return u8(1u << trigger);
}

constexpr auto trigger_hold_ms_default   = u16(200);
constexpr auto trigger_double_ms_default = u16(250);

struct TriggerConfig {
    u8  slots     = 0; // trigger_bit() of every trigger that has an action
    u16 hold_ms   = 0;
    u16 double_ms = 0;

    auto has(const u8 trigger) const -> bool {
        return (slots & trigger_bit(trigger)) != 0;
    }
};

struct KeyTrigger {
    enum class State : u8 {
        Idle,
        Pressed,    // first press, not resolved yet
        Holding,    // hold is down
        WaitDouble, // released, waiting for the second press
        DoubleHeld, // double is down
        Ignored,    // pressed, but nothing to do until released (see cancel())
    };

    State state   = State::Idle;
    bool  pressed = false;
    u32   since   = 0; // time of the event that entered the state

    // a debounced key edge
    template <class Emit>
    auto key(const TriggerConfig& config, bool pressed, u32 now, Emit&& emit) -> void;
    // timeouts; call at least every few ms while busy()
    template <class Emit>
    auto tick(const TriggerConfig& config, u32 now, Emit&& emit) -> void;

    // a timeout may be pending (conservative: also a long press without hold); otherwise no ticks needed
    auto busy() const -> bool {
        return state == State::Pressed || state == State::WaitDouble;
    }

    // forget the key without emitting anything (the caller released its actions); if the key is still
    // pressed, its release is ignored
    auto cancel() -> void {
        enter(pressed ? State::Ignored : State::Idle, since);
    }

  private:
    static constexpr auto resolve_slots = u8(trigger_bit(Trigger::Tap) | trigger_bit(Trigger::Double) | trigger_bit(Trigger::Hold));

    auto enter(const State next, const u32 now) -> void {
        state = next;
        since = now;
    }

    // wrap-safe "now is at or after since + ms"
    static auto elapsed(const u32 since, const u32 now, const u32 ms) -> bool {
        return now - since >= ms;
    }

    template <class Emit>
    static auto tap(const TriggerConfig& config, Emit& emit) -> void {
        if(config.has(Trigger::Tap)) {
            emit(Trigger::Tap, true);
            emit(Trigger::Tap, false);
        }
    }
};

template <class Emit>
auto KeyTrigger::key(const TriggerConfig& config, const bool down, const u32 now, Emit&& emit) -> void {
    if(down == pressed) {
        return;
    }
    // a timeout that is due counts before the edge (the tick may come late)
    tick(config, now, emit);
    pressed = down;

    if(state == State::Ignored) {
        if(!down) {
            enter(State::Idle, now);
        }
        return;
    }
    if(config.has(Trigger::Press)) {
        emit(Trigger::Press, down);
    }
    const auto resolve = (config.slots & resolve_slots) != 0;

    switch(state) {
    case State::Idle:
        if(down && resolve) {
            enter(State::Pressed, now);
        }
        break;
    case State::Pressed: // released before the hold time (or no hold set)
        if(config.has(Trigger::Double)) {
            enter(State::WaitDouble, now);
        } else {
            tap(config, emit);
            enter(State::Idle, now);
        }
        break;
    case State::Holding:
        emit(Trigger::Hold, false);
        enter(State::Idle, now);
        break;
    case State::WaitDouble: // second press in time
        emit(Trigger::Double, true);
        enter(State::DoubleHeld, now);
        break;
    case State::DoubleHeld:
        emit(Trigger::Double, false);
        enter(State::Idle, now);
        break;
    case State::Ignored:
        break;
    }
}

template <class Emit>
auto KeyTrigger::tick(const TriggerConfig& config, const u32 now, Emit&& emit) -> void {
    switch(state) {
    case State::Pressed:
        if(config.has(Trigger::Hold) && elapsed(since, now, config.hold_ms)) {
            emit(Trigger::Hold, true);
            enter(State::Holding, now);
        }
        break;
    case State::WaitDouble:
        if(elapsed(since, now, config.double_ms)) {
            tap(config, emit);
            enter(State::Idle, now);
        }
        break;
    default:
        break;
    }
}
} // namespace freex
