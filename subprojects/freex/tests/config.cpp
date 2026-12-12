// blob, store, config
#include <assert.h>
#include <noxx/array.hpp>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "freex/config.hpp"
#include "freex/crc.hpp"
#include "freex/proto.hpp"

using namespace freex;

namespace {
// fake flash: two sectors, nor semantics (erase -> 0xff, write ands), power loss injection
constexpr auto sector_a = u32(0x75000);
constexpr auto sector_b = u32(0x76000);

auto flash          = noxx::Array<noxx::Array<u8, store_sector>, 2>();
auto write_budget   = long(-1); // bytes that may still be written, -1: unlimited ("power loss" at 0)
auto erase_fails    = false;
auto erase_count    = 0;
auto changing_count = 0;

auto at(const u32 addr, const usize size) -> u8* {
    const auto s   = addr >= sector_b ? 1 : 0;
    const auto off = addr - (s ? sector_b : sector_a);
    assert(addr >= sector_a && off + size <= store_sector);
    return &flash[s][off];
}
} // namespace

namespace freex::platform {
auto flash_read(const u32 addr, const noxx::Span<u8> buf) -> bool {
    memcpy(buf.data, at(addr, buf.size()), buf.size());
    return true;
}

auto flash_erase(const u32 addr) -> bool {
    assert(addr == sector_a || addr == sector_b);
    if(erase_fails) {
        return false;
    }
    erase_count += 1;
    memset(at(addr, store_sector), 0xff, store_sector);
    return true;
}

auto flash_write(const u32 addr, const noxx::Span<const u8> data) -> bool {
    const auto p = at(addr, data.size());
    for(auto i = usize(0); i < data.size(); i += 1) {
        if(write_budget == 0) {
            return false;
        }
        if(write_budget > 0) {
            write_budget -= 1;
        }
        p[i] &= data[i];
    }
    return true;
}

auto config_changing() -> void {
    changing_count += 1;
}
} // namespace freex::platform

namespace {
auto flash_reset() -> void {
    memset(&flash, 0xff, sizeof(flash));
    write_budget = -1;
    erase_fails  = false;
    erase_count  = 0;
}

// ---- helpers ----

auto blob  = noxx::Array<u8, blob_max_size>();
auto blob2 = noxx::Array<u8, blob_max_size>();

// after a change of the body: CRC again
auto fix_crc(u8* const b, const usize size) -> void {
    noxx::store_le<u32>(b + 8, crc32(crc32(0, {b, 8}), {b + 12, size - 12}));
}

// a keymap that uses every action type and a step pool
auto full_steps = noxx::Array<MacroStep, 6>();

auto full_keymap(Keymap* const m) -> void {
    *m = Keymap();
    for(auto& s : full_steps.data) {
        s = MacroStep();
    }
    auto b                      = &m->keys[0][0];
    b->actions[Trigger::Press]  = Action{.type = ActionType::Key, .u = {.key = {0x04, 0x02}}};
    b->actions[Trigger::Tap]    = Action{.type = ActionType::Consumer, .u = {.consumer = 0xe9}};
    b->actions[Trigger::Double] = Action{.type = ActionType::MouseButton, .u = {.buttons = 0x11}};
    b->actions[Trigger::Hold] =
        Action{.type = ActionType::MouseMove, .u = {.move = {-5, 7, -127, 127, 20}}};
    b->hold_ms                 = 300;
    b->double_ms               = 0x1234;
    b                          = &m->keys[1][2];
    b->actions[Trigger::Press] = Action{.type = ActionType::Profile, .u = {.profile = {ProfileOp::Momentary, 3}}};
    b->actions[Trigger::Tap] =
        Action{.type = ActionType::Absolute, .u = {.absolute = {32767, 0, 0x1f}}};
    b->actions[Trigger::Double] = Action{.type = ActionType::Touch, .u = {.touch = {100, 200, TouchMode::Tap}}};
    b->actions[Trigger::Hold] =
        Action{.type = ActionType::Swipe, .u = {.swipe = {1, 2, 32767, 4, 500, 255}}};
    m->keys[3][1].actions[Trigger::Press] =
        Action{.type = ActionType::Macro, .u = {.macro = {1, 5, MacroMode::Toggle, 9}}};
    m->keys[3][2].actions[Trigger::Hold] = Action{.type = ActionType::Profile, .u = {.profile = {ProfileOp::Next, 0}}};
    full_steps[0]                        = MacroStep{.op = MacroOp::Tap, .action = {.type = ActionType::Key, .u = {.key = {0x05, 0}}}};
    full_steps[1]                        = MacroStep{.op = MacroOp::Down, .action = {.type = ActionType::Touch, .u = {.touch = {5, 6, TouchMode::Hold}}}};
    full_steps[2]                        = MacroStep{.op = MacroOp::Delay, .delay_ms = 1000};
    full_steps[3]                        = MacroStep{.op = MacroOp::Up, .action = {.type = ActionType::Touch, .u = {.touch = {5, 6, TouchMode::Hold}}}};
    full_steps[4]                        = MacroStep{.op = MacroOp::Tap, .action = {.type = ActionType::Absolute, .u = {.absolute = {7, 8, 1}}}};
    full_steps[5]                        = MacroStep{.op = MacroOp::Down, .action = {.type = ActionType::MouseMove, .u = {.move = {1, 1, 0, 0, 0}}}};
    m->steps                             = full_steps.data;
    m->step_count                        = 6;
}

constexpr auto bindings_off = usize(blob_header_size + blob_globals_size);
constexpr auto lights_off   = bindings_off + blob_bindings_size;
constexpr auto steps_off    = lights_off + blob_lights_size;

auto full_settings(Settings* const s) -> void {
    blob_default_settings(*s);
    s->key_light_idle_s = 0x1234;
    s->lights[0][0]     = KeyLight{{1, 2, 3}, {4, 5, 6}, 700};
    s->lights[3][2]     = KeyLight{{0, 0, 0}, {255, 128, 0}, lights_key_fade_max_ms};
}

auto full_blob(u8* const buf) -> usize {
    auto m = Keymap();
    auto s = Settings();
    full_keymap(&m);
    full_settings(&s);
    const auto n = blob_build(m, &s, {buf, blob_max_size});
    assert(n == steps_off + 6 * blob_step_size);
    return n;
}

// offset of an action record: profile, key, trigger
auto action_off(int p, int k, int t) -> usize {
    return bindings_off + usize(p * engine_keys + k) * blob_binding_size + usize(t) * blob_action_size;
}

auto light_off(int p, int k) -> usize {
    return lights_off + usize(p * engine_keys + k) * blob_light_size;
}

auto step_off(int i) -> usize {
    return steps_off + usize(i) * blob_step_size;
}

// the same blob in version 1 (no globals, no lights)
auto to_v1(const u8* const v2, const usize n, u8* const out) -> usize {
    auto o = usize(0);
    memcpy(out, v2, blob_header_size);
    o += blob_header_size;
    memcpy(out + o, v2 + bindings_off, blob_bindings_size);
    o += blob_bindings_size;
    memcpy(out + o, v2 + steps_off, n - steps_off);
    o += n - steps_off;
    noxx::store_le<u16>(out + 4, 1);
    noxx::store_le<u16>(out + 6, u16(o));
    fix_crc(out, o);
    return o;
}

// mutate one byte of a valid blob, fix the CRC, expect the error at the offset
auto expect_error(const usize size, const usize off, const u8 value, const u8 error, const usize at_off) -> void {
    memcpy(blob2.data, blob.data, size);
    blob2[off] = value;
    fix_crc(blob2.data, size);
    auto r  = BlobResult();
    auto m  = Keymap();
    auto st = Settings();
    memset((void*)&m, 0x5a, sizeof(m));
    memset((void*)&st, 0x5a, sizeof(st));
    static auto steps = noxx::Array<MacroStep, blob_max_steps>();
    const auto  ok    = blob_parse({blob2.data, size}, &m, steps.data, &st, &r);
    if(ok || r.error != error || r.offset != at_off) {
        fprintf(stderr, "byte %zu = %02x: ok %d error %d offset %d, expected error %d offset %zu\n", off, value, ok,
                r.error, r.offset, error, at_off);
        assert(false);
    }
    // nothing decoded
    const auto mp = (const u8*)&m;
    for(auto i = usize(0); i < sizeof(m); i += 1) {
        assert(mp[i] == 0x5a);
    }
    const auto sp = (const u8*)&st;
    for(auto i = usize(0); i < sizeof(st); i += 1) {
        assert(sp[i] == 0x5a);
    }
}

// ---- blob ----

auto test_blob() -> void {
    assert(crc32(0, {(const u8*)"123456789", 9}) == 0xcbf43926u);
    assert(crc32(crc32(0, {(const u8*)"1234", 4}), {(const u8*)"56789", 5}) == 0xcbf43926u);
    assert(blob_max_steps == 208);

    // default: a / b / c on every profile, lights off, round trip
    static auto m    = Keymap();
    static auto m2   = Keymap();
    auto        st   = Settings();
    auto        st2  = Settings();
    auto        zero = Settings();
    blob_default_keymap(m);
    blob_default_settings(st);
    memset((void*)&zero, 0, sizeof(zero));
    auto n = blob_build(m, &st, {blob.data, blob.size()});
    assert(n == steps_off);
    assert(blob_build(m, nullptr, {blob2.data, blob2.size()}) == n && memcmp(blob.data, blob2.data, n) == 0);
    auto        r     = BlobResult();
    static auto steps = noxx::Array<MacroStep, blob_max_steps>();
    memset((void*)&st2, 0x5a, sizeof(st2));
    assert(blob_parse({blob.data, n}, &m2, steps.data, &st2, &r) && r.error == BlobError::None);
    assert(memcmp(&st2, &zero, sizeof(zero)) == 0);
    assert(m2.keys[2][1].actions[Trigger::Press].type == ActionType::Key);
    assert(m2.keys[2][1].actions[Trigger::Press].u.key.usage == 0x05);
    assert(m2.step_count == 0);
    assert(blob_build(m2, &st2, {blob2.data, blob2.size()}) == n && memcmp(blob.data, blob2.data, n) == 0);

    // every action type: decoded values, byte-identical round trip
    n = full_blob(blob.data);
    assert(blob_parse({blob.data, n}, &m2, steps.data, &st2, &r));
    assert(st2.key_light_idle_s == 0x1234 && st2.lights[0][0].idle.b == 3 && st2.lights[0][0].press.r == 4 &&
           st2.lights[0][0].fade_ms == 700 && st2.lights[3][2].press.g == 128 && st2.lights[1][1].press.r == 0);
    assert(m2.steps == steps.data && m2.step_count == 6);
    assert(m2.keys[0][0].hold_ms == 300 && m2.keys[0][0].double_ms == 0x1234);
    assert(m2.keys[0][0].actions[Trigger::Hold].u.move.dx == -5 && m2.keys[0][0].actions[Trigger::Hold].u.move.wheel == -127);
    assert(m2.keys[1][2].actions[Trigger::Hold].u.swipe.x1 == 32767 && m2.keys[1][2].actions[Trigger::Hold].u.swipe.steps == 255);
    assert(m2.keys[3][1].actions[Trigger::Press].u.macro.count == 5 && m2.keys[3][1].actions[Trigger::Press].u.macro.repeat == 9);
    assert(steps[2].op == MacroOp::Delay && steps[2].delay_ms == 1000);
    assert(steps[1].action.u.touch.y == 6);
    assert(blob_build(m2, &st2, {blob2.data, blob2.size()}) == n && memcmp(blob.data, blob2.data, n) == 0);
    // validation only; keymap only; settings only
    assert(blob_parse({blob.data, n}, nullptr, nullptr, nullptr, nullptr));
    assert(blob_parse({blob.data, n}, &m2, steps.data, nullptr, nullptr));
    assert(blob_parse({blob.data, n}, nullptr, nullptr, &st2, nullptr) && st2.lights[0][0].fade_ms == 700);

    // version 1: the same keymap, settings at their defaults; a v1 with more steps than v2 allows
    {
        static auto v1 = noxx::Array<u8, blob_max_size>();
        const auto  n1 = to_v1(blob.data, n, v1.data);
        assert(n1 == n - blob_globals_size - blob_lights_size);
        static auto m1 = Keymap();
        memset((void*)&st2, 0x5a, sizeof(st2));
        static auto steps1 = noxx::Array<MacroStep, blob_max_steps>();
        assert(blob_parse({v1.data, n1}, &m1, steps1.data, &st2, &r));
        assert(memcmp(&st2, &zero, sizeof(zero)) == 0);
        assert(::memcmp(&m1.keys, &m2.keys, sizeof(m1.keys)) == 0 && m1.step_count == 6);
        assert(memcmp(steps1.data, steps.data, 6 * sizeof(steps[0])) == 0);
        // an error offset is the one in the v1 blob
        const auto a1 = blob_header_size + action_off(2, 0, Trigger::Tap) - bindings_off;
        v1[a1 + 11]   = 1;
        fix_crc(v1.data, n1);
        assert(!blob_parse({v1.data, n1}, nullptr, nullptr, nullptr, &r) && r.error == BlobError::Reserved && r.offset == a1 + 11);
        v1[a1 + 11] = 0;
        // 209 steps fit in a v1 blob, not in the step pool
        const auto big = blob_header_size + blob_bindings_size + (blob_max_steps + 1) * blob_step_size;
        assert(big <= blob_max_size);
        memset(v1.data + blob_header_size + blob_bindings_size, 0, big - blob_header_size - blob_bindings_size);
        for(auto i = 0; i < blob_max_steps + 1; i += 1) {
            v1[blob_header_size + blob_bindings_size + i * blob_step_size] = MacroOp::Delay;
        }
        // (the keymap's macro refers to steps 1..5: still inside)
        noxx::store_le<u16>(v1.data + 14, blob_max_steps + 1);
        noxx::store_le<u16>(v1.data + 6, u16(big));
        fix_crc(v1.data, big);
        assert(!blob_parse({v1.data, big}, nullptr, nullptr, nullptr, &r) && r.error == BlobError::Length && r.offset == 14);
    }

    // header
    expect_error(n, 0, 'x', BlobError::Header, 0);
    expect_error(n, 4, 3, BlobError::Header, 4);
    expect_error(n, 4, 0, BlobError::Header, 4);
    expect_error(n, 4, 1, BlobError::Length, 14); // a v2 body read as v1
    expect_error(n, 6, u8(n + 1), BlobError::Length, 6);
    expect_error(n, 12, 3, BlobError::Header, 12);
    expect_error(n, 13, 2, BlobError::Header, 13);
    expect_error(n, 14, 5, BlobError::Length, 14);
    // CRC (not fixed)
    memcpy(blob2.data, blob.data, n);
    blob2[n - 1] ^= 1;
    assert(!blob_parse({blob2.data, n}, nullptr, nullptr, nullptr, &r) && r.error == BlobError::Crc && r.offset == 8);
    // short
    assert(!blob_parse({blob.data, 10}, nullptr, nullptr, nullptr, &r) && r.error == BlobError::Length);
    // size vs. the length field
    assert(!blob_parse({blob.data, n - 1}, nullptr, nullptr, nullptr, &r) && r.error == BlobError::Length && r.offset == 6);

    // globals, lights
    expect_error(n, blob_header_size + 2, 1, BlobError::Reserved, blob_header_size + 2);
    expect_error(n, blob_header_size + 15, 1, BlobError::Reserved, blob_header_size + 15);
    expect_error(n, light_off(3, 2) + 6, (lights_key_fade_max_ms + 1) & 0xff, BlobError::Param, light_off(3, 2) + 6);
    expect_error(n, light_off(1, 0) + 7, 0xff, BlobError::Param, light_off(1, 0) + 6);

    // actions
    const auto a = action_off(2, 0, Trigger::Tap); // None
    expect_error(n, a, ActionType::Count, BlobError::Type, a);
    expect_error(n, a + 11, 1, BlobError::Reserved, a + 11);
    const auto key = action_off(0, 0, Trigger::Press);
    expect_error(n, key + 3, 1, BlobError::Reserved, key + 3);
    const auto cons = action_off(0, 0, Trigger::Tap);
    expect_error(n, cons + 2, 0x10, BlobError::Param, cons + 1); // 0x10e9 > 0xfff
    const auto btn = action_off(0, 0, Trigger::Double);
    expect_error(n, btn + 1, 0x20, BlobError::Param, btn + 1);
    const auto mv = action_off(0, 0, Trigger::Hold);
    expect_error(n, mv + 3, 0x80, BlobError::Param, mv + 3);
    expect_error(n, mv + 4, 0x80, BlobError::Param, mv + 4);
    const auto prof = action_off(1, 2, Trigger::Press);
    expect_error(n, prof + 1, 3, BlobError::Param, prof + 1);
    expect_error(n, prof + 2, 4, BlobError::Param, prof + 2);
    const auto next = action_off(3, 2, Trigger::Hold);
    expect_error(n, next + 2, 1, BlobError::Param, next + 2); // Next takes no index
    const auto abs = action_off(1, 2, Trigger::Tap);
    expect_error(n, abs + 2, 0x80, BlobError::Param, abs + 1); // x = 0xffff
    expect_error(n, abs + 5, 0x20, BlobError::Param, abs + 5);
    const auto touch = action_off(1, 2, Trigger::Double);
    expect_error(n, touch + 4, 0x80, BlobError::Param, touch + 3);
    expect_error(n, touch + 5, 2, BlobError::Param, touch + 5);
    const auto sw = action_off(1, 2, Trigger::Hold);
    expect_error(n, sw + 6, 0x80, BlobError::Param, sw + 5);
    const auto mac = action_off(3, 1, Trigger::Press);
    expect_error(n, mac + 1, 2, BlobError::Macro, mac + 1); // first 2 + count 5 > 6
    expect_error(n, mac + 3, 0, BlobError::Macro, mac + 1); // empty
    expect_error(n, mac + 5, 3, BlobError::Param, mac + 5);
    expect_error(n, mac + 7, 1, BlobError::Reserved, mac + 7);

    // steps
    const auto s0 = step_off(0);
    expect_error(n, s0, MacroOp::Delay + 1, BlobError::Op, s0);
    expect_error(n, s0 + 1, 1, BlobError::Reserved, s0 + 1);
    expect_error(n, s0 + 2, 1, BlobError::Op, s0 + 2);                  // delay on a tap
    expect_error(n, s0 + 4, ActionType::None, BlobError::Type, s0 + 4); // tap of nothing
    expect_error(n, s0 + 4, ActionType::Profile, BlobError::Type, s0 + 4);
    expect_error(n, s0 + 4, ActionType::Swipe, BlobError::Type, s0 + 4);
    expect_error(n, s0 + 4, ActionType::Macro, BlobError::Type, s0 + 4);
    const auto s1 = step_off(1);
    expect_error(n, s1 + 4 + 5, TouchMode::Tap, BlobError::Param, s1 + 4 + 5); // touch tap in a step
    const auto s2 = step_off(2);
    expect_error(n, s2 + 4, ActionType::Key, BlobError::Type, s2 + 4); // delay with an action

    // the largest blob fits, one step more does not
    static auto many = noxx::Array<MacroStep, blob_max_steps + 1>();
    for(auto i = 0; i < blob_max_steps + 1; i += 1) {
        many[i] = MacroStep{.op = MacroOp::Delay, .delay_ms = u16(i)};
    }
    blob_default_keymap(m);
    m.steps      = many.data;
    m.step_count = blob_max_steps;
    n            = blob_build(m, nullptr, {blob.data, blob.size()});
    assert(n != 0 && n <= blob_max_size && n > blob_max_size - blob_step_size);
    assert(blob_parse({blob.data, n}, &m2, steps.data, nullptr, &r) && steps[blob_max_steps - 1].delay_ms == blob_max_steps - 1);
    m.step_count = blob_max_steps + 1;
    assert(blob_build(m, nullptr, {blob.data, blob.size()}) == 0);
}

// ---- store ----

auto accept_all(noxx::Span<const u8> /*data*/) -> bool {
    return true;
}

auto reject_all(noxx::Span<const u8> /*data*/) -> bool {
    return false;
}

auto test_store() -> void {
    auto        st  = Store();
    static auto buf = noxx::Array<u8, store_max_data>();
    auto        d1  = noxx::Array<u8, 100>::uninit();
    auto        d2  = noxx::Array<u8, 3000>::uninit();
    auto        d3  = noxx::Array<u8, 50>::uninit();
    memset(d1.data, 1, d1.size());
    memset(d2.data, 2, d2.size());
    memset(d3.data, 3, d3.size());

    // empty
    flash_reset();
    st.init(sector_a, sector_b);
    assert(st.load(buf.data, accept_all) == 0 && st.active() == -1);

    // first save -> A, second -> B, third -> A; the newest wins at load
    assert(st.save({d1.data, d1.size()}) && st.active() == 0 && st.sequence == 1);
    assert(st.save({d2.data, d2.size()}) && st.active() == 1 && st.sequence == 2);
    st.init(sector_a, sector_b);
    assert(st.load(buf.data, accept_all) == d2.size() && st.active() == 1 && memcmp(buf.data, d2.data, d2.size()) == 0);
    assert(st.save({d3.data, d3.size()}) && st.active() == 0 && st.sequence == 3);
    st.init(sector_a, sector_b);
    assert(st.load(buf.data, accept_all) == d3.size() && st.active() == 0 && st.sequence == 3);

    // power loss at every point of a save: the previous record or the new one, never anything else
    for(auto budget = 0l; budget < long(d1.size() + store_header_size); budget += 7) {
        flash_reset();
        st.init(sector_a, sector_b);
        assert(st.save({d2.data, d2.size()}));
        assert(st.save({d3.data, d3.size()})); // A = d2 (1)... B = d3 (2)
        write_budget = budget;
        assert(!st.save({d1.data, d1.size()})); // into A
        write_budget = -1;
        st.init(sector_a, sector_b);
        assert(st.load(buf.data, accept_all) == d3.size() && memcmp(buf.data, d3.data, d3.size()) == 0 && st.active() == 1);
        // the next save goes to A again and works
        assert(st.save({d1.data, d1.size()}) && st.active() == 0 && st.sequence == 3);
    }
    // erase fails: the record in use stays
    erase_fails = true;
    assert(!st.save({d2.data, d2.size()}) && st.active() == 0);
    erase_fails = false;

    // a damaged newer record: the older one
    flash_reset();
    st.init(sector_a, sector_b);
    assert(st.save({d1.data, d1.size()}) && st.save({d2.data, d2.size()}));
    flash[1][store_header_size + 5] ^= 0xff;
    st.init(sector_a, sector_b);
    assert(st.load(buf.data, accept_all) == d1.size() && st.active() == 0 && st.highest == 1);

    // not accepted: the older one; none accepted: nothing, and a save keeps the newest record
    flash_reset();
    st.init(sector_a, sector_b);
    assert(st.save({d1.data, d1.size()}) && st.save({d2.data, d2.size()})); // A d1 1, B d2 2
    st.init(sector_a, sector_b);
    assert(st.load(buf.data, [](const noxx::Span<const u8> data) { return data[0] != 2; }) == d1.size() && st.active() == 0 && st.highest == 2);
    assert(st.save({d3.data, d3.size()}) && st.active() == 1 && st.sequence == 3);
    flash_reset();
    st.init(sector_a, sector_b);
    assert(st.save({d1.data, d1.size()})); // A d1 1
    st.init(sector_a, sector_b);
    assert(st.load(buf.data, reject_all) == 0 && st.active() == -1 && st.highest == 1);
    assert(st.save({d3.data, d3.size()}) && st.active() == 1 && st.sequence == 2); // A kept
    assert(memcmp(&flash[0][store_header_size], d1.data, d1.size()) == 0);

    // sequence wraps
    flash_reset();
    st.init(sector_a, sector_b);
    st.highest = 0xffffffffu;
    assert(st.save({d1.data, d1.size()}) && st.sequence == 0);
    assert(st.save({d2.data, d2.size()}) && st.sequence == 1);
    st.init(sector_a, sector_b);
    assert(st.load(buf.data, accept_all) == d2.size() && st.sequence == 1);

    // too large; the largest
    static auto big = noxx::Array<u8, store_max_data + 1>();
    assert(!st.save({big.data, big.size()}));
    assert(st.save({big.data, store_max_data}));
    st.init(sector_a, sector_b);
    assert(st.load(buf.data, accept_all) == store_max_data);

    // erase: nothing left
    assert(st.erase() && st.active() == -1);
    st.init(sector_a, sector_b);
    assert(st.load(buf.data, accept_all) == 0);
}

// ---- config service ----

auto cfg = Config();

auto command(const u8 cmd, const u8* const payload, const usize size, u8* const out, usize* const out_size) -> u8 {
    static auto pbuf = noxx::Array<u8, proto_max_payload>();
    if(size != 0) {
        memcpy(pbuf.data, payload, size);
    }
    auto       p  = noxx::SpanReader(noxx::Span<const u8>{pbuf.data, size});
    auto       o  = noxx::SpanWriter(noxx::Span<u8>{out, proto_max_payload - 1});
    const auto st = cfg.command(cmd, p, o);
    *out_size     = proto_max_payload - 1 - o.buf.size;
    return st;
}

// read the whole blob in use through config_read
auto read_all(u8* const dest) -> usize {
    auto out   = noxx::Array<u8, proto_max_payload>::uninit();
    auto on    = usize(0);
    auto total = usize(0);
    for(auto off = u16(0);; off += 200) {
        const auto req = noxx::Array<u8, 4>{{u8(off), u8(off >> 8), 200, 0}};
        assert(command(Command::ConfigRead, req.data, 4, out.data, &on) == Status::Ok);
        total = noxx::load_le<u16>(out.data);
        memcpy(dest + off, out.data + 2, on - 2);
        if(on - 2 < 200) {
            assert(off + on - 2 == total);
            return total;
        }
    }
}

auto write_all(const u8* const src, const usize size) -> void {
    auto out = noxx::Array<u8, proto_max_payload>::uninit();
    auto req = noxx::Array<u8, 300>::uninit();
    auto on  = usize(0);
    for(auto off = usize(0); off < size; off += 250) {
        const auto n = size - off < 250 ? size - off : 250;
        noxx::store_le<u16>(req.data, u16(off));
        memcpy(req.data + 2, src + off, n);
        assert(command(Command::ConfigWrite, req.data, 2 + n, out.data, &on) == Status::Ok && on == 0);
    }
}

auto commit(const usize size, u8* const out, usize* const on) -> u8 {
    auto req = noxx::Array<u8, 2>::uninit();
    noxx::store_le<u16>(req.data, u16(size));
    return command(Command::ConfigCommit, req.data, 2, out, on);
}

auto test_config() -> void {
    static auto got = noxx::Array<u8, blob_max_size>();
    static auto def = noxx::Array<u8, blob_max_size>();
    auto        out = noxx::Array<u8, proto_max_payload>::uninit();
    auto        on  = usize(0);

    // nothing stored: the default
    flash_reset();
    cfg.init(sector_a, sector_b);
    assert(cfg.source == ConfigSource::Default);
    assert(cfg.keymap.keys[0][2].actions[Trigger::Press].u.key.usage == 0x06);
    const auto dn = read_all(def.data);
    assert(dn == cfg.size && blob_parse({def.data, dn}, nullptr, nullptr, nullptr, nullptr));

    // read parameters
    auto req = noxx::Array<u8, 8>();
    noxx::store_le<u16>(req.data, u16(dn));
    noxx::store_le<u16>(req.data + 2, 10);
    assert(command(Command::ConfigRead, req.data, 4, out.data, &on) == Status::Ok && on == 2); // at the end: nothing
    noxx::store_le<u16>(req.data, u16(dn + 1));
    assert(command(Command::ConfigRead, req.data, 4, out.data, &on) == Status::BadParameter && on == 0);
    noxx::store_le<u16>(req.data, 0);
    noxx::store_le<u16>(req.data + 2, proto_max_payload - 3);
    assert(command(Command::ConfigRead, req.data, 4, out.data, &on) == Status::Ok && on == proto_max_payload - 1);
    noxx::store_le<u16>(req.data + 2, proto_max_payload - 2);
    assert(command(Command::ConfigRead, req.data, 4, out.data, &on) == Status::BadParameter);
    assert(command(Command::ConfigRead, req.data, 3, out.data, &on) == Status::BadParameter);
    // write parameters: inside the staging buffer only
    noxx::store_le<u16>(req.data, blob_max_size - 2);
    assert(command(Command::ConfigWrite, req.data, 4, out.data, &on) == Status::Ok);
    assert(command(Command::ConfigWrite, req.data, 5, out.data, &on) == Status::BadParameter);
    assert(command(Command::ConfigWrite, req.data, 1, out.data, &on) == Status::BadParameter);

    // write + commit: stored, applied, readable
    const auto n = full_blob(blob.data);
    write_all(blob.data, n);
    changing_count = 0;
    assert(commit(n, out.data, &on) == Status::Ok && on == 4 && out[0] == 1 && out[1] == 0);
    assert(changing_count == 1 && cfg.source == ConfigSource::Stored);
    assert(cfg.keymap.keys[3][1].actions[Trigger::Press].type == ActionType::Macro);
    assert(cfg.keymap.steps == cfg.steps.data && cfg.keymap.step_count == 6);
    assert(cfg.settings.lights[0][0].fade_ms == 700 && cfg.settings.key_light_idle_s == 0x1234);
    assert(read_all(got.data) == n && memcmp(got.data, blob.data, n) == 0);

    // an invalid blob: bad config with error + offset, nothing changes
    memcpy(blob2.data, blob.data, n);
    blob2[action_off(0, 1, 0)] = 0x77;
    fix_crc(blob2.data, n);
    write_all(blob2.data, n);
    changing_count = 0;
    assert(commit(n, out.data, &on) == Status::BadConfig && on == 3);
    assert(out[0] == BlobError::Type && usize(noxx::load_le<u16>(out.data + 1)) == action_off(0, 1, 0));
    assert(commit(n - 1, out.data, &on) == Status::BadConfig && out[0] == BlobError::Length);
    assert(commit(blob_max_size + 1, out.data, &on) == Status::BadConfig && out[0] == BlobError::Length);
    assert(command(Command::ConfigCommit, req.data, 3, out.data, &on) == Status::BadParameter);
    assert(changing_count == 0 && read_all(got.data) == n && memcmp(got.data, blob.data, n) == 0);
    assert(cfg.store.sequence == 1);

    // storage error: nothing changes
    blob_default_keymap(cfg.keymap); // (overwritten below only if applied)
    blob_parse({cfg.active.data, cfg.size}, &cfg.keymap, cfg.steps.data, &cfg.settings, nullptr);
    write_all(def.data, dn);
    write_budget = 10;
    assert(commit(dn, out.data, &on) == Status::StorageError && changing_count == 0);
    write_budget = -1;
    assert(read_all(got.data) == n && memcmp(got.data, blob.data, n) == 0);
    assert(cfg.keymap.keys[3][1].actions[Trigger::Press].type == ActionType::Macro);

    // reboot: the stored one
    cfg.init(sector_a, sector_b);
    assert(cfg.source == ConfigSource::Stored && cfg.store.sequence == 1 && cfg.keymap.step_count == 6);
    assert(read_all(got.data) == n && memcmp(got.data, blob.data, n) == 0);

    // a second commit, then reset: the default, nothing stored
    write_all(def.data, dn);
    assert(commit(dn, out.data, &on) == Status::Ok && out[0] == 2); // the failed save left nothing intact
    erase_count    = 0;
    changing_count = 0;
    assert(command(Command::ConfigReset, nullptr, 0, out.data, &on) == Status::Ok && on == 0);
    assert(erase_count == 2 && changing_count == 1 && cfg.source == ConfigSource::Default);
    assert(read_all(got.data) == dn && memcmp(got.data, def.data, dn) == 0);
    assert(command(Command::ConfigReset, req.data, 1, out.data, &on) == Status::BadParameter);
    cfg.init(sector_a, sector_b);
    assert(cfg.source == ConfigSource::Default);

    // a stored blob the firmware does not accept (other version): default, and kept until a commit
    memcpy(blob2.data, blob.data, n);
    blob2[4] = 3;
    fix_crc(blob2.data, n);
    auto st = Store();
    st.init(sector_a, sector_b);
    assert(st.save({blob2.data, n}));
    cfg.init(sector_a, sector_b);
    assert(cfg.source == ConfigSource::Default);
    write_all(blob.data, n);
    assert(commit(n, out.data, &on) == Status::Ok);
    assert(memcmp(&flash[0][store_header_size], blob2.data, n) == 0);

    // a stored version 1 blob (older firmware) is loaded and read back as it is; lights off
    {
        static auto v1 = noxx::Array<u8, blob_max_size>();
        const auto  n1 = to_v1(blob.data, n, v1.data);
        flash_reset();
        st.init(sector_a, sector_b);
        assert(st.save({v1.data, n1}));
        cfg.init(sector_a, sector_b);
        assert(cfg.source == ConfigSource::Stored && cfg.keymap.step_count == 6);
        assert(cfg.keymap.keys[3][1].actions[Trigger::Press].type == ActionType::Macro);
        assert(cfg.settings.lights[0][0].fade_ms == 0 && cfg.settings.key_light_idle_s == 0);
        assert(read_all(got.data) == n1 && memcmp(got.data, v1.data, n1) == 0);
        // and committed as it is
        write_all(v1.data, n1);
        assert(commit(n1, out.data, &on) == Status::Ok);
    }

    assert(command(0x7f, nullptr, 0, out.data, &on) == Status::UnknownCommand);
}

// the default and the every-type blob for the Python codec's test (check_fxconfig.py)
auto dump_blobs(const char* const dir) -> void {
    auto        path = noxx::Array<char, 512>::uninit();
    static auto m    = Keymap();
    blob_default_keymap(m);
    auto n = blob_build(m, nullptr, {blob.data, blob.size()});
    snprintf(path.data, path.size(), "%s/default.bin", dir);
    auto f = fopen(path.data, "wb");
    assert(f != nullptr && fwrite(blob.data, 1, n, f) == n);
    fclose(f);
    n = full_blob(blob.data);
    snprintf(path.data, path.size(), "%s/full.bin", dir);
    f = fopen(path.data, "wb");
    assert(f != nullptr && fwrite(blob.data, 1, n, f) == n);
    fclose(f);
    n = to_v1(blob.data, n, blob2.data);
    snprintf(path.data, path.size(), "%s/full-v1.bin", dir);
    f = fopen(path.data, "wb");
    assert(f != nullptr && fwrite(blob2.data, 1, n, f) == n);
    fclose(f);
}

} // namespace

auto main() -> int {
    if(getenv("FREEX_DUMP_DIR") != nullptr) {
        dump_blobs(getenv("FREEX_DUMP_DIR"));
    }
    test_blob();
    test_store();
    test_config();
    printf("config: ok\n");
    return 0;
}
