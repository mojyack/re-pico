// hid, trigger and engine
#include <assert.h>
#include <noxx/array.hpp>
#include <stdio.h>
#include <string.h>

#include "freex/engine.hpp"

using namespace freex;

namespace {
// fake platform: record every report
struct Report {
    u8 id;
    u8 size;
    u8 data[8];
};

auto reports             = noxx::Array<Report, 256>();
auto report_count        = 0;
auto fail_sends          = 0; // the next n sends fail
auto profile_events      = noxx::Array<int, 8>();
auto profile_event_count = 0;

auto clear() -> void {
    report_count        = 0;
    profile_event_count = 0;
}
} // namespace

namespace freex::platform {
auto hid_send(const u8 report_id, const noxx::Span<const u8> report) -> bool {
    if(fail_sends > 0) {
        fail_sends -= 1;
        return false;
    }
    assert(report_count < 256 && report.size() <= 8);
    reports[report_count].id   = report_id;
    reports[report_count].size = u8(report.size());
    memcpy(reports[report_count].data, report.data, report.size());
    report_count += 1;
    return true;
}

auto profile_changed(const u8 profile) -> void {
    assert(profile_event_count < 8);
    profile_events[profile_event_count] = profile;
    profile_event_count += 1;
}
} // namespace freex::platform

namespace {
// keyboard report i: modifiers and the first two usages
auto check_kbd(int i, u8 mods, u8 k0, u8 k1) -> void {
    assert(i < report_count);
    const auto r = &reports[i];
    if(r->id != HidReport::Keyboard || r->data[0] != mods || r->data[2] != k0 || r->data[3] != k1) {
        fprintf(stderr, "report %d: id %d mods %02x keys %02x %02x, expected mods %02x keys %02x %02x\n", i, r->id,
                r->data[0], r->data[2], r->data[3], mods, k0, k1);
        assert(false);
    }
}

// ---- hid ----

auto test_hid() -> void {
    auto hid = Hid();
    clear();

    // the same usage from two sources: one press, one release
    hid.key(0x04, 0, true);
    hid.key(0x04, 0, true);
    hid.key(0x05, 0x02, true);
    hid.key(0x04, 0, false);
    hid.key(0x04, 0, false);
    hid.key(0x05, 0x02, false);
    assert(report_count == 4);
    check_kbd(0, 0x00, 0x04, 0);
    check_kbd(1, 0x02, 0x04, 0x05);
    check_kbd(2, 0x02, 0x05, 0); // press order kept, no hole
    check_kbd(3, 0x00, 0, 0);

    // modifier usages are modifier bits
    clear();
    hid.key(0xe1, 0, true);
    hid.key(0, 0x02, true); // the same modifier again: no report
    hid.key(0xe1, 0, false);
    hid.key(0, 0x02, false);
    assert(report_count == 2);
    check_kbd(0, 0x02, 0, 0);
    check_kbd(1, 0x00, 0, 0);

    // 7th key is dropped, and its release does nothing
    clear();
    for(auto i = 0; i < 7; i += 1) {
        hid.key((u8)(0x04 + i), 0, true);
    }
    assert(report_count == 6);
    hid.key(0x0a, 0, false);
    assert(report_count == 6);
    hid.release_all();
    assert(report_count == 7);
    check_kbd(6, 0, 0, 0);
    hid.release_all(); // nothing held: no report
    assert(report_count == 7);

    // consumer: the newest held usage is reported
    clear();
    hid.consumer(0x00e9, true);
    hid.consumer(0x00ea, true);
    hid.consumer(0x00ea, false);
    hid.consumer(0x00e9, false);
    assert(report_count == 4);
    assert(reports[0].id == HidReport::Consumer && reports[0].data[0] == 0xe9 && reports[0].data[1] == 0);
    assert(reports[1].data[0] == 0xea);
    assert(reports[2].data[0] == 0xe9);
    assert(reports[3].data[0] == 0 && reports[3].data[1] == 0);

    // mouse: buttons stay in the movement reports
    clear();
    hid.buttons(0x01, true);
    hid.move(-2, 300, 1, 0);
    hid.move(0, 0, 0, 0); // nothing to send
    hid.buttons(0x01, false);
    assert(report_count == 3);
    assert(reports[0].id == HidReport::Mouse && reports[0].size == hid_mouse_size && reports[0].data[0] == 1);
    const auto move = noxx::to_array<u8>({0x01, 0xfe, 0xff, 0x2c, 0x01, 0x01, 0x00});
    assert(memcmp(reports[1].data, move.data, move.size()) == 0);
    assert(reports[2].data[0] == 0);
}

// ---- trigger ----

auto trace = noxx::Array<char, 256>();

auto trace_emit(const u8 trigger, const bool down) -> void {
    static const auto names = noxx::to_array("ptdh");
    const auto        n     = usize(strlen(trace.data));
    assert(n + 2 < trace.size());
    trace[n]     = down ? (char)(names[trigger] - 32) : names[trigger]; // upper case = down
    trace[n + 1] = 0;
}

// run a script of key edges: "+t" press at t ms, "-t" release, ".t" tick only
auto run(const u8 slots, const char* script) -> const char* {
    const auto config = TriggerConfig{slots, 200, 250};
    auto       key    = KeyTrigger();
    trace[0]          = 0;
    auto p            = (const char*)(script);
    while(*p) {
        const auto op  = char(*p++);
        auto       now = u32(0);
        while(*p >= '0' && *p <= '9') {
            now = now * 10 + (u32)(*p++ - '0');
        }
        while(*p == ' ') {
            p += 1;
        }
        for(auto t = u32(now > 20 ? now - 20 : 0); t < now; t += 5) {
            key.tick(config, t, trace_emit); // ticks before the event
        }
        if(op == '.') {
            key.tick(config, now, trace_emit);
        } else {
            key.key(config, op == '+', now, trace_emit);
        }
    }
    return trace.data;
}

#define P trigger_bit(Trigger::Press)
#define T trigger_bit(Trigger::Tap)
#define D trigger_bit(Trigger::Double)
#define H trigger_bit(Trigger::Hold)

auto expect(const char* got, const char* want, const char* what) -> void {
    if(strcmp(got, want) != 0) {
        fprintf(stderr, "%s: got \"%s\", expected \"%s\"\n", what, got, want);
        assert(false);
    }
}

auto test_trigger() -> void {
    expect(run(P, "+0 -1000"), "Pp", "press only");
    expect(run(0, "+0 -100"), "", "nothing set");
    expect(run(T, "+0 -100"), "Tt", "tap at release");
    expect(run(T, "+0 -1000"), "Tt", "long press without hold is a tap");
    expect(run(T | H, "+0 -100"), "Tt", "tap before the hold time");
    expect(run(T | H, "+0 .199 .200 -1000"), "Hh", "hold at 200 ms, up at release");
    expect(run(T | H, "+0 -2000"), "Hh", "late tick: hold before release");
    expect(run(T | D, "+0 -50 .299 .300"), "Tt", "tap after the double window");
    expect(run(T | D, "+0 -50 +200 -260"), "Dd", "double");
    expect(run(T | D, "+0 -50 +301 -350 .700"), "TtTt", "second press too late: two taps");
    expect(run(D, "+0 -50 .400"), "", "double only, single press: nothing");
    expect(run(P | T | H, "+0 -100"), "PpTt", "press is real time beside the others");
    expect(run(P | T | H, "+0 .250 -300"), "PHph", "press and hold");
    expect(run(T | D | H, "+0 .300 -400"), "Hh", "hold wins over double");
    expect(run(T | D | H, "+0 -50 +100 .600 -700"), "Dd", "second press held: double, not hold");

    // cancel while pressed: the release is ignored
    const auto config = TriggerConfig{T | H, 200, 250};
    auto       key    = KeyTrigger();
    trace[0]          = 0;
    key.key(config, true, 0, trace_emit);
    key.cancel();
    key.tick(config, 500, trace_emit);
    key.key(config, false, 600, trace_emit);
    expect(trace.data, "", "cancelled");
    assert(key.state == KeyTrigger::State::Idle && !key.busy());
    // timer wrap
    key.key(config, true, 0xffffff00u, trace_emit);
    key.tick(config, 0xffffff00u + 199, trace_emit);
    expect(trace.data, "", "wrap, before");
    key.tick(config, 0x00000010u, trace_emit);
    expect(trace.data, "H", "wrap, hold");
}

// ---- engine ----

auto key_action(u8 usage, u8 mods) -> Action {
    auto a            = Action{.type = ActionType::Key};
    a.u.key.usage     = usage;
    a.u.key.modifiers = mods;
    return a;
}

auto profile_action(u8 op, u8 index) -> Action {
    auto a            = Action{.type = ActionType::Profile};
    a.u.profile.op    = op;
    a.u.profile.index = index;
    return a;
}

auto test_engine() -> void {
    static auto map = Keymap();
    map             = Keymap();
    // profile 0: k1 = a, k2 = tap b / hold momentary profile 1, k3 = next profile
    map.keys[0][0].actions[Trigger::Press] = key_action(0x04, 0);
    map.keys[0][1].actions[Trigger::Tap]   = key_action(0x05, 0);
    map.keys[0][1].actions[Trigger::Hold]  = profile_action(ProfileOp::Momentary, 1);
    map.keys[0][2].actions[Trigger::Press] = profile_action(ProfileOp::Next, 0);
    // profile 1: k1 = shift+c, k3 = mouse move right every 20 ms
    map.keys[1][0].actions[Trigger::Press] = key_action(0x06, 0x02);
    auto move                              = Action{.type = ActionType::MouseMove};
    move.u.move.dx                         = 5;
    move.u.move.interval_ms                = 20;
    map.keys[1][2].actions[Trigger::Press] = move;
    // profile 2: k1 = consumer volume up, k2 = set profile 0
    auto vol                               = Action{.type = ActionType::Consumer};
    vol.u.consumer                         = 0xe9;
    map.keys[2][0].actions[Trigger::Press] = vol;
    map.keys[2][1].actions[Trigger::Press] = profile_action(ProfileOp::Set, 0);

    static auto hid    = Hid();
    static auto engine = Engine();
    hid                = Hid();
    engine.init(hid, map);
    clear();

    // real-time key
    engine.key(0, true, 0);
    engine.key(0, false, 50);
    assert(report_count == 2);
    check_kbd(0, 0, 0x04, 0);
    check_kbd(1, 0, 0, 0);

    // tap: two reports at the release
    clear();
    engine.key(1, true, 100);
    assert(report_count == 0 && engine.busy());
    engine.key(1, false, 150);
    assert(report_count == 2 && !engine.busy());
    check_kbd(0, 0, 0x05, 0);
    check_kbd(1, 0, 0, 0);

    // k1 held, then k2 held into momentary profile 1: k1's 'a' is released, k1 stays silent
    clear();
    engine.key(0, true, 1000);
    engine.key(1, true, 1010);
    engine.tick(1210);
    assert(engine.profile == 1 && profile_event_count == 1 && profile_events[0] == 1);
    assert(report_count == 2);
    check_kbd(0, 0, 0x04, 0);
    check_kbd(1, 0, 0, 0);
    engine.key(0, false, 1300); // ignored
    assert(report_count == 2);
    // in profile 1: k1 = shift+c, the 'a' of profile 0 is not used
    engine.key(0, true, 1400);
    check_kbd(2, 0x02, 0x06, 0);
    // releasing k2 goes back to profile 0 and releases k1's shift+c
    engine.key(1, false, 1500);
    assert(engine.profile == 0 && profile_event_count == 2 && profile_events[1] == 0);
    assert(report_count == 4);
    check_kbd(3, 0, 0, 0);
    engine.key(0, false, 1600); // ignored: no report
    assert(report_count == 4);

    // mouse move repeats while held (profile 1 through the momentary key)
    clear();
    engine.key(1, true, 2000);
    engine.tick(2200);
    assert(engine.profile == 1);
    engine.key(2, true, 2200);
    assert(report_count == 1 && reports[0].id == HidReport::Mouse && reports[0].data[1] == 5);
    for(auto t = u32(2205); t <= 2260; t += 5) {
        engine.tick(t);
    }
    assert(report_count == 4); // 2220, 2240, 2260
    engine.tick(2400);         // late tick: one report, no burst
    assert(report_count == 5);
    engine.key(2, false, 2410);
    engine.tick(2500);
    assert(report_count == 5);
    engine.key(1, false, 2600);
    assert(engine.profile == 0);

    // next profile (k3 in profile 0) -> 1, then profile 1 has no k3-next; set 2 from outside
    clear();
    engine.key(2, true, 3000);
    engine.key(2, false, 3050);
    assert(engine.profile == 1 && engine.base_profile == 1);
    engine.set_profile(2);
    assert(engine.profile == 2 && profile_event_count == 1); // no callback from outside
    // consumer held, then set 0 by k2: the consumer usage is released
    engine.key(0, true, 3100);
    engine.key(1, true, 3110);
    assert(engine.profile == 0);
    assert(report_count == 2 && reports[0].data[0] == 0xe9 && reports[1].data[0] == 0);
    engine.key(1, false, 3200);
    engine.key(0, false, 3210);
    assert(report_count == 2);

    // release_all while holding
    clear();
    engine.key(0, true, 4000);
    engine.release_all();
    assert(report_count == 2);
    check_kbd(1, 0, 0, 0);
    engine.key(0, false, 4100);
    assert(report_count == 2);
}

// ---- lost reports, absolute, touch ----

auto u16_at(const Report* const r, const int i) -> u16 {
    return (u16)(r->data[i] | r->data[i + 1] << 8);
}

auto test_hid_more() -> void {
    auto hid = Hid();
    clear();

    // a lost release is sent again by flush
    hid.key(0x04, 0, true);
    fail_sends = 1;
    hid.key(0x04, 0, false);
    assert(report_count == 1 && hid.pending == 1 << HidReport::Keyboard);
    assert(hid.flush());
    assert(report_count == 2 && hid.pending == 0);
    check_kbd(1, 0, 0, 0);
    // a later change of the same report clears it too
    fail_sends = 1;
    hid.key(0x05, 0, true);
    hid.key(0x06, 0, true);
    assert(hid.pending == 0 && report_count == 3);
    check_kbd(2, 0, 0x05, 0x06);
    hid.release_all();
    // a lost movement is not repeated, a lost button change is
    clear();
    fail_sends = 1;
    hid.move(3, 0, 0, 0);
    assert(hid.pending == 0 && report_count == 0);
    fail_sends = 1;
    hid.buttons(1, true);
    assert(hid.pending == 1 << HidReport::Mouse);
    hid.move(3, 0, 0, 0); // carries the button
    assert(hid.pending == 0 && report_count == 1 && reports[0].data[0] == 1 && reports[0].data[1] == 3);
    hid.buttons(1, false);

    // absolute: move, then buttons at that position; clamped
    clear();
    hid.abs_move(40000, 100);
    hid.abs_buttons(1, true);
    hid.abs_buttons(1, true);
    hid.abs_buttons(1, false);
    hid.abs_buttons(1, false);
    hid.abs_move(32767, 100); // same position: nothing
    assert(report_count == 3);
    assert(reports[0].id == HidReport::Absolute && reports[0].size == hid_absolute_size);
    assert(reports[0].data[0] == 0 && u16_at(&reports[0], 1) == 32767 && u16_at(&reports[0], 3) == 100);
    assert(reports[1].data[0] == 1 && reports[2].data[0] == 0);

    // touch: two holders, one contact
    clear();
    hid.touch(true, 10, 20);
    hid.touch_move(30, 40);
    hid.touch(true, 30, 40); // second holder, same place: nothing
    hid.touch(false, 0, 0);
    hid.touch(false, 0, 0);
    hid.touch_move(50, 50); // not down: nothing
    assert(report_count == 3);
    assert(reports[0].id == HidReport::Touch && reports[0].data[0] == 1 && u16_at(&reports[0], 2) == 10 &&
           u16_at(&reports[0], 4) == 20 && reports[0].data[6] == 1);
    assert(reports[1].data[0] == 1 && u16_at(&reports[1], 2) == 30);
    assert(reports[2].data[0] == 0 && u16_at(&reports[2], 2) == 30 && reports[2].data[6] == 1);
    // release_all lifts it
    clear();
    hid.touch(true, 1, 1);
    hid.abs_buttons(2, true);
    hid.release_all();
    assert(report_count == 4 && reports[2].id == HidReport::Absolute && reports[2].data[0] == 0 &&
           reports[3].id == HidReport::Touch && reports[3].data[0] == 0);
}

// ---- timed actions ----

auto step(u8 op, Action a) -> MacroStep {
    return MacroStep{.op = op, .action = a};
}

auto delay(u16 ms) -> MacroStep {
    return MacroStep{.op = MacroOp::Delay, .delay_ms = ms};
}

auto macro_action(u16 first, u16 count, u8 mode, u8 repeat) -> Action {
    auto a           = Action{.type = ActionType::Macro};
    a.u.macro.first  = first;
    a.u.macro.count  = count;
    a.u.macro.mode   = mode;
    a.u.macro.repeat = repeat;
    return a;
}

auto ticks(Engine& engine, u32 from, u32 to) -> void {
    for(auto t = u32(from); t <= to; t += 5) {
        engine.tick(t);
    }
}

auto test_timed() -> void {
    static auto map   = Keymap();
    static auto steps = noxx::Array<MacroStep, 16>();
    map               = Keymap();
    // 0-3: tap a, delay 100, shift down, tap b (shift held at the end: released by the stop)
    steps[0] = step(MacroOp::Tap, key_action(0x04, 0));
    steps[1] = delay(100);
    steps[2] = step(MacroOp::Down, key_action(0xe1, 0));
    steps[3] = step(MacroOp::Tap, key_action(0x05, 0));
    // 4-6: button 1 down, delay 30, button 1 up
    auto btn       = Action{.type = ActionType::MouseButton};
    btn.u.buttons  = 1;
    steps[4]       = step(MacroOp::Down, btn);
    steps[5]       = delay(30);
    steps[6]       = step(MacroOp::Up, btn);
    map.steps      = steps.data;
    map.step_count = 7;

    map.keys[0][0].actions[Trigger::Press] = macro_action(0, 4, MacroMode::Once, 2);
    map.keys[0][1].actions[Trigger::Press] = macro_action(4, 3, MacroMode::WhileHeld, 0);
    map.keys[0][2].actions[Trigger::Tap]   = macro_action(4, 3, MacroMode::Toggle, 0);
    // profile 1: absolute click, touch tap, swipe
    auto abs                               = Action{.type = ActionType::Absolute};
    abs.u.absolute.x                       = 1000;
    abs.u.absolute.y                       = 2000;
    abs.u.absolute.buttons                 = 1;
    map.keys[1][0].actions[Trigger::Press] = abs;
    auto touch                             = Action{.type = ActionType::Touch};
    touch.u.touch.x                        = 5;
    touch.u.touch.y                        = 6;
    touch.u.touch.mode                     = TouchMode::Tap;
    map.keys[1][1].actions[Trigger::Press] = touch;
    auto swipe                             = Action{.type = ActionType::Swipe};
    swipe.u.swipe.x0                       = 0;
    swipe.u.swipe.y0                       = 100;
    swipe.u.swipe.x1                       = 400;
    swipe.u.swipe.y1                       = 100;
    swipe.u.swipe.duration_ms              = 100;
    swipe.u.swipe.steps                    = 4;
    map.keys[1][2].actions[Trigger::Press] = swipe;

    static auto hid    = Hid();
    static auto engine = Engine();
    hid                = Hid();
    engine.init(hid, map);

    // once, 2 passes, the key released at once
    clear();
    engine.key(0, true, 0);
    engine.key(0, false, 10);
    assert(report_count == 2); // a down, a up; then the delay
    check_kbd(0, 0, 0x04, 0);
    check_kbd(1, 0, 0, 0);
    ticks(engine, 15, 95);
    assert(report_count == 2);
    engine.tick(100);
    assert(report_count == 5); // shift, shift+b, b up: the pass ends
    check_kbd(2, 0x02, 0, 0);
    check_kbd(3, 0x02, 0x05, 0);
    check_kbd(4, 0x02, 0, 0);
    ticks(engine, 105, 400);
    assert(!engine.busy());
    // pass 2 at the next tick: a, (delay), shift again (counted: no report), b; the stop releases shift
    assert(report_count == 10);
    check_kbd(5, 0x02, 0x04, 0);
    check_kbd(6, 0x02, 0, 0);
    check_kbd(7, 0x02, 0x05, 0);
    check_kbd(8, 0x02, 0, 0);
    check_kbd(9, 0x00, 0, 0);
    for(auto i = 0; i < 10; i += 1) {
        assert(reports[i].id == HidReport::Keyboard);
    }

    // while held: passes until released, the current pass finishes
    clear();
    engine.key(1, true, 1000);
    assert(report_count == 1 && reports[0].data[0] == 1);
    ticks(engine, 1005, 1100); // up at 1030, next pass at 1035, up at 1065, pass at 1070, ...
    engine.key(1, false, 1101);
    ticks(engine, 1105, 1300);
    assert(!engine.busy());
    assert(report_count % 2 == 0 && report_count >= 6);
    assert(reports[report_count - 1].data[0] == 0);
    // a short tap still plays one whole pass
    clear();
    engine.key(1, true, 2000);
    engine.key(1, false, 2005);
    ticks(engine, 2010, 2200);
    assert(report_count == 2 && reports[0].data[0] == 1 && reports[1].data[0] == 0);

    // toggle (on a tap trigger): runs until tapped again; the stop releases the button at once
    clear();
    engine.key(2, true, 3000);
    engine.key(2, false, 3010); // tap -> start
    ticks(engine, 3015, 3200);
    assert(engine.busy() && report_count >= 8);
    engine.key(2, true, 3201);
    engine.key(2, false, 3211); // second tap -> stop
    assert(!engine.busy());
    assert(reports[report_count - 1].data[0] == 0);
    const auto n = int(report_count);
    ticks(engine, 3215, 3400);
    assert(report_count == n);

    // release_all stops a macro and releases its keys
    clear();
    engine.key(0, true, 4000);
    engine.key(0, false, 4010);
    engine.tick(4100); // shift + b held... b released; shift held
    engine.release_all();
    assert(!engine.busy());
    check_kbd(report_count - 1, 0, 0, 0);

    // no free player: dropped
    clear();
    for(auto i = 0; i < engine_players + 1; i += 1) {
        engine.key(0, true, 5000 + (u32)i * 2);
        engine.key(0, false, 5001 + (u32)i * 2);
    }
    for(const auto& p : engine.players.data) {
        assert(p.action.type != ActionType::None);
    }
    engine.release_all();

    // profile 1
    engine.set_profile(1);
    // absolute click: move, press, release
    clear();
    engine.key(0, true, 6000);
    engine.key(0, false, 6050);
    assert(report_count == 3);
    assert(reports[0].id == HidReport::Absolute && reports[0].data[0] == 0 && u16_at(&reports[0], 1) == 1000 &&
           u16_at(&reports[0], 3) == 2000);
    assert(reports[1].data[0] == 1 && reports[2].data[0] == 0);
    // touch tap: contact for 50 ms whatever the key does
    clear();
    engine.key(1, true, 7000);
    engine.key(1, false, 7005);
    assert(report_count == 1 && reports[0].id == HidReport::Touch && reports[0].data[0] == 1);
    ticks(engine, 7010, 7045);
    assert(report_count == 1);
    engine.tick(7050);
    assert(report_count == 2 && reports[1].data[0] == 0);
    // swipe: contact at x0, 4 moves of 25 ms, the last one at x1, then the lift
    clear();
    engine.key(2, true, 8000);
    engine.key(2, false, 8005);
    ticks(engine, 8010, 8200);
    assert(report_count == 6);
    assert(reports[0].data[0] == 1 && u16_at(&reports[0], 2) == 0);
    assert(u16_at(&reports[1], 2) == 100 && u16_at(&reports[2], 2) == 200 && u16_at(&reports[3], 2) == 300);
    assert(reports[4].data[0] == 1 && u16_at(&reports[4], 2) == 400);
    assert(reports[5].data[0] == 0 && u16_at(&reports[5], 2) == 400);
    assert(!engine.busy());
}

} // namespace

auto main() -> int {
    test_hid();
    test_hid_more();
    test_timed();
    test_trigger();
    test_engine();
    printf("engine: ok\n");
    return 0;
}
