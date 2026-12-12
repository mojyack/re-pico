#include <noxx/array.hpp>
#include <noxx/endian.hpp>

#include "blob.hpp"
#include "crc.hpp"

namespace freex {
namespace {
constexpr auto buttons_mask = u8((1u << hid_mouse_buttons) - 1);

auto blob_crc(const u8* const blob, const usize size) -> u32 {
    return crc32(crc32(0, {blob, 8}), {blob + 12, size - 12});
}

auto fail(BlobResult& result, const u8 error, const usize offset) -> bool {
    result.error  = error;
    result.offset = u16(offset);
    return false;
}

// bytes from..11 of the action record must be 0
auto zero_from(const u8* const a, const int from, const usize offset, BlobResult& result) -> bool {
    for(auto i = from; i < blob_action_size; i += 1) {
        if(a[i] != 0) {
            return fail(result, BlobError::Reserved, offset + usize(i));
        }
    }
    return true;
}

auto coord_ok(const u8* const p) -> bool {
    return noxx::load_le<u16>(p) <= hid_abs_max;
}

// one action record at blob offset `offset`; in_step: inside a macro step (fewer types allowed)
auto parse_action(const u8* const a, const usize offset, const bool in_step, const u16 step_count, Action* const out, BlobResult& result) -> bool {
    auto act  = Action();
    act.type  = a[0];
    auto used = 1; // bytes in use, the rest must be 0
    switch(a[0]) {
    case ActionType::None:
        break;
    case ActionType::Key:
        act.u.key.usage     = a[1];
        act.u.key.modifiers = a[2];
        used                = 3;
        break;
    case ActionType::Consumer:
        act.u.consumer = noxx::load_le<u16>(a + 1);
        if(act.u.consumer > 0xfff) {
            return fail(result, BlobError::Param, offset + 1);
        }
        used = 3;
        break;
    case ActionType::MouseButton:
        act.u.buttons = a[1];
        if((a[1] & ~buttons_mask) != 0) {
            return fail(result, BlobError::Param, offset + 1);
        }
        used = 2;
        break;
    case ActionType::MouseMove:
        act.u.move.dx          = i8(a[1]);
        act.u.move.dy          = i8(a[2]);
        act.u.move.wheel       = i8(a[3]);
        act.u.move.pan         = i8(a[4]);
        act.u.move.interval_ms = a[5];
        if(a[3] == 0x80) {
            return fail(result, BlobError::Param, offset + 3);
        }
        if(a[4] == 0x80) {
            return fail(result, BlobError::Param, offset + 4);
        }
        used = 6;
        break;
    case ActionType::Profile:
        if(in_step) {
            return fail(result, BlobError::Type, offset);
        }
        act.u.profile.op    = a[1];
        act.u.profile.index = a[2];
        if(a[1] > ProfileOp::Momentary) {
            return fail(result, BlobError::Param, offset + 1);
        }
        if(a[1] == ProfileOp::Next ? a[2] != 0 : a[2] >= engine_profiles) {
            return fail(result, BlobError::Param, offset + 2);
        }
        used = 3;
        break;
    case ActionType::Absolute:
        act.u.absolute.x       = noxx::load_le<u16>(a + 1);
        act.u.absolute.y       = noxx::load_le<u16>(a + 3);
        act.u.absolute.buttons = a[5];
        if(!coord_ok(a + 1)) {
            return fail(result, BlobError::Param, offset + 1);
        }
        if(!coord_ok(a + 3)) {
            return fail(result, BlobError::Param, offset + 3);
        }
        if((a[5] & ~buttons_mask) != 0) {
            return fail(result, BlobError::Param, offset + 5);
        }
        used = 6;
        break;
    case ActionType::Touch:
        act.u.touch.x    = noxx::load_le<u16>(a + 1);
        act.u.touch.y    = noxx::load_le<u16>(a + 3);
        act.u.touch.mode = a[5];
        if(!coord_ok(a + 1)) {
            return fail(result, BlobError::Param, offset + 1);
        }
        if(!coord_ok(a + 3)) {
            return fail(result, BlobError::Param, offset + 3);
        }
        // a macro step's down / up pair is matched on the whole action: contact only
        if(a[5] > (in_step ? TouchMode::Hold : TouchMode::Tap)) {
            return fail(result, BlobError::Param, offset + 5);
        }
        used = 6;
        break;
    case ActionType::Swipe:
        if(in_step) {
            return fail(result, BlobError::Type, offset);
        }
        for(auto i = 0; i < 4; i += 1) {
            if(!coord_ok(a + 1 + 2 * i)) {
                return fail(result, BlobError::Param, offset + 1 + 2 * usize(i));
            }
        }
        act.u.swipe.x0          = noxx::load_le<u16>(a + 1);
        act.u.swipe.y0          = noxx::load_le<u16>(a + 3);
        act.u.swipe.x1          = noxx::load_le<u16>(a + 5);
        act.u.swipe.y1          = noxx::load_le<u16>(a + 7);
        act.u.swipe.duration_ms = noxx::load_le<u16>(a + 9);
        act.u.swipe.steps       = a[11];
        used                    = 12;
        break;
    case ActionType::Macro: {
        if(in_step) {
            return fail(result, BlobError::Type, offset);
        }
        const auto first = noxx::load_le<u16>(a + 1);
        const auto count = noxx::load_le<u16>(a + 3);
        if(!(count != 0 && first < step_count && count <= step_count - first)) {
            return fail(result, BlobError::Macro, offset + 1);
        }
        if(a[5] > MacroMode::Toggle) {
            return fail(result, BlobError::Param, offset + 5);
        }
        act.u.macro.first  = first;
        act.u.macro.count  = count;
        act.u.macro.mode   = a[5];
        act.u.macro.repeat = a[6];
        used               = 7;
    } break;
    default:
        return fail(result, BlobError::Type, offset);
    }
    if(!zero_from(a, used, offset, result)) {
        return false;
    }
    if(out != nullptr) {
        *out = act;
    }
    return true;
}

auto parse_step(const u8* const s, const usize offset, const u16 step_count, MacroStep* const out, BlobResult& result) -> bool {
    const auto op    = s[0];
    const auto delay = noxx::load_le<u16>(s + 2);
    if(op > MacroOp::Delay) {
        return fail(result, BlobError::Op, offset);
    }
    if(s[1] != 0) {
        return fail(result, BlobError::Reserved, offset + 1);
    }
    const auto a = s + 4;
    if(op == MacroOp::Delay) {
        if(a[0] != ActionType::None) {
            return fail(result, BlobError::Type, offset + 4);
        }
    } else {
        if(delay != 0) {
            return fail(result, BlobError::Op, offset + 2);
        }
        if(a[0] == ActionType::None) {
            return fail(result, BlobError::Type, offset + 4);
        }
    }
    auto step     = MacroStep();
    step.op       = op;
    step.delay_ms = delay;
    if(!parse_action(a, offset + 4, true, step_count, &step.action, result)) {
        return false;
    }
    if(out != nullptr) {
        *out = step;
    }
    return true;
}

// byte offsets of the sections of a blob of version v with step_count steps
struct Layout {
    usize globals;
    usize bindings;
    usize lights;
    usize steps;
    usize size;
};

auto layout(const u16 version, const u16 step_count) -> Layout {
    auto l     = Layout();
    l.globals  = blob_header_size;
    l.bindings = l.globals + (version >= 2 ? blob_globals_size : 0);
    l.lights   = l.bindings + blob_bindings_size;
    l.steps    = l.lights + (version >= 2 ? blob_lights_size : 0);
    l.size     = l.steps + usize(step_count) * blob_step_size;
    return l;
}

auto parse_settings(const u8* const blob, const Layout& l, const bool present, Settings* const out, BlobResult& result) -> bool {
    auto s = Settings();
    if(present) {
        const auto g       = blob + l.globals;
        s.key_light_idle_s = noxx::load_le<u16>(g);
        for(auto i = usize(2); i < blob_globals_size; i += 1) {
            if(g[i] != 0) {
                return fail(result, BlobError::Reserved, l.globals + i);
            }
        }
        auto off = l.lights;
        for(auto p = 0; p < engine_profiles; p += 1) {
            for(auto k = 0; k < engine_keys; k += 1) {
                const auto r = blob + off;
                auto&      c = s.lights[p][k];
                c.idle       = {r[0], r[1], r[2]};
                c.press      = {r[3], r[4], r[5]};
                c.fade_ms    = noxx::load_le<u16>(r + 6);
                if(c.fade_ms > lights_key_fade_max_ms) {
                    return fail(result, BlobError::Param, off + 6);
                }
                off += blob_light_size;
            }
        }
    }
    if(out != nullptr) {
        *out = s;
    }
    return true;
}

auto parse_body(const u8* const blob, const Layout& l, const u16 step_count, Keymap* const keymap, MacroStep* const steps, BlobResult& result) -> bool {
    auto off = l.bindings;
    for(auto p = 0; p < engine_profiles; p += 1) {
        for(auto k = 0; k < engine_keys; k += 1) {
            const auto b = keymap != nullptr ? &keymap->keys[p][k] : nullptr;
            for(auto t = 0; t < Trigger::Count; t += 1) {
                if(!parse_action(blob + off, off, false, step_count, b != nullptr ? &b->actions[t] : nullptr, result)) {
                    return false;
                }
                off += blob_action_size;
            }
            if(b != nullptr) {
                b->hold_ms   = noxx::load_le<u16>(blob + off);
                b->double_ms = noxx::load_le<u16>(blob + off + 2);
            }
            off += 4;
        }
    }
    off = l.steps;
    for(auto i = u16(0); i < step_count; i += 1) {
        if(!parse_step(blob + off, off, step_count, steps != nullptr ? &steps[i] : nullptr, result)) {
            return false;
        }
        off += blob_step_size;
    }
    if(keymap != nullptr) {
        keymap->steps      = steps;
        keymap->step_count = step_count;
    }
    return true;
}

auto build_action(u8* const a, const Action& act) -> void {
    for(auto i = 0; i < blob_action_size; i += 1) {
        a[i] = 0;
    }
    a[0] = act.type;
    switch(act.type) {
    case ActionType::Key:
        a[1] = act.u.key.usage;
        a[2] = act.u.key.modifiers;
        break;
    case ActionType::Consumer:
        noxx::store_le<u16>(a + 1, act.u.consumer);
        break;
    case ActionType::MouseButton:
        a[1] = act.u.buttons;
        break;
    case ActionType::MouseMove:
        a[1] = u8(act.u.move.dx);
        a[2] = u8(act.u.move.dy);
        a[3] = u8(act.u.move.wheel);
        a[4] = u8(act.u.move.pan);
        a[5] = act.u.move.interval_ms;
        break;
    case ActionType::Profile:
        a[1] = act.u.profile.op;
        a[2] = act.u.profile.index;
        break;
    case ActionType::Absolute:
        noxx::store_le<u16>(a + 1, act.u.absolute.x);
        noxx::store_le<u16>(a + 3, act.u.absolute.y);
        a[5] = act.u.absolute.buttons;
        break;
    case ActionType::Touch:
        noxx::store_le<u16>(a + 1, act.u.touch.x);
        noxx::store_le<u16>(a + 3, act.u.touch.y);
        a[5] = act.u.touch.mode;
        break;
    case ActionType::Swipe:
        noxx::store_le<u16>(a + 1, act.u.swipe.x0);
        noxx::store_le<u16>(a + 3, act.u.swipe.y0);
        noxx::store_le<u16>(a + 5, act.u.swipe.x1);
        noxx::store_le<u16>(a + 7, act.u.swipe.y1);
        noxx::store_le<u16>(a + 9, act.u.swipe.duration_ms);
        a[11] = act.u.swipe.steps;
        break;
    case ActionType::Macro:
        noxx::store_le<u16>(a + 1, act.u.macro.first);
        noxx::store_le<u16>(a + 3, act.u.macro.count);
        a[5] = act.u.macro.mode;
        a[6] = act.u.macro.repeat;
        break;
    default:
        break;
    }
}
} // namespace

auto blob_parse(const noxx::Span<const u8> span, Keymap* const keymap, MacroStep* const steps, Settings* const settings, BlobResult* result) -> bool {
    auto dummy = BlobResult();
    if(result == nullptr) {
        result = &dummy;
    }
    auto&      r    = *result;
    const auto blob = span.data;
    const auto size = span.size();
    r               = BlobResult();
    if(size < blob_header_size) {
        return fail(r, BlobError::Length, size);
    }
    if(noxx::load_le<u32>(blob) != blob_magic) {
        return fail(r, BlobError::Header, 0);
    }
    const auto version = noxx::load_le<u16>(blob + 4);
    if(version < 1 || version > blob_version) {
        return fail(r, BlobError::Header, 4);
    }
    if(noxx::load_le<u16>(blob + 6) != size || size > blob_max_size) {
        return fail(r, BlobError::Length, 6);
    }
    if(noxx::load_le<u32>(blob + 8) != blob_crc(blob, size)) {
        return fail(r, BlobError::Crc, 8);
    }
    if(blob[12] != engine_profiles) {
        return fail(r, BlobError::Header, 12);
    }
    if(blob[13] != engine_keys) {
        return fail(r, BlobError::Header, 13);
    }
    const auto step_count = noxx::load_le<u16>(blob + 14);
    const auto l          = layout(version, step_count);
    // (a version 1 blob may have more steps than fit beside the version 2 sections)
    if(size != l.size || step_count > blob_max_steps) {
        return fail(r, BlobError::Length, 14);
    }
    // validate everything first, then decode: the outputs are only touched for a valid blob
    if(!parse_settings(blob, l, version >= 2, nullptr, r) || !parse_body(blob, l, step_count, nullptr, nullptr, r)) {
        return false;
    }
    if(keymap != nullptr) {
        parse_body(blob, l, step_count, keymap, steps, r);
    }
    if(settings != nullptr) {
        parse_settings(blob, l, version >= 2, settings, r);
    }
    return true;
}

auto blob_build(const Keymap& keymap, const Settings* const settings, const noxx::Span<u8> span) -> usize {
    const auto steps = keymap.steps != nullptr ? keymap.step_count : u16(0);
    if(steps > blob_max_steps) {
        return 0;
    }
    const auto l = layout(blob_version, steps);
    if(l.size > span.size()) {
        return 0;
    }
    const auto buf = span.data;
    for(auto i = usize(0); i < l.size; i += 1) {
        buf[i] = 0;
    }
    noxx::store_le<u32>(buf, blob_magic);
    noxx::store_le<u16>(buf + 4, blob_version);
    noxx::store_le<u16>(buf + 6, u16(l.size));
    buf[12] = engine_profiles;
    buf[13] = engine_keys;
    noxx::store_le<u16>(buf + 14, steps);
    auto off = l.bindings;
    for(auto p = 0; p < engine_profiles; p += 1) {
        for(auto k = 0; k < engine_keys; k += 1) {
            const auto& b = keymap.keys[p][k];
            for(auto t = 0; t < Trigger::Count; t += 1) {
                build_action(buf + off, b.actions[t]);
                off += blob_action_size;
            }
            noxx::store_le<u16>(buf + off, b.hold_ms);
            noxx::store_le<u16>(buf + off + 2, b.double_ms);
            off += 4;
        }
    }
    if(settings != nullptr) {
        noxx::store_le<u16>(buf + l.globals, settings->key_light_idle_s);
        off = l.lights;
        for(auto p = 0; p < engine_profiles; p += 1) {
            for(auto k = 0; k < engine_keys; k += 1) {
                const auto& c = settings->lights[p][k];
                const auto  r = buf + off;
                r[0]          = c.idle.r;
                r[1]          = c.idle.g;
                r[2]          = c.idle.b;
                r[3]          = c.press.r;
                r[4]          = c.press.g;
                r[5]          = c.press.b;
                noxx::store_le<u16>(r + 6, c.fade_ms);
                off += blob_light_size;
            }
        }
    }
    off = l.steps;
    for(auto i = u16(0); i < steps; i += 1) {
        const auto& s = keymap.steps[i];
        buf[off]      = s.op;
        buf[off + 1]  = 0;
        noxx::store_le<u16>(buf + off + 2, s.delay_ms);
        build_action(buf + off + 4, s.action);
        off += blob_step_size;
    }
    noxx::store_le<u32>(buf + 8, blob_crc(buf, l.size));
    return l.size;
}

auto blob_default_keymap(Keymap& keymap) -> void {
    constexpr auto usages = noxx::Array<u8, engine_keys>{{0x04, 0x05, 0x06}}; // a, b, c
    keymap                = Keymap();
    for(auto p = 0; p < engine_profiles; p += 1) {
        for(auto k = 0; k < engine_keys; k += 1) {
            auto& a       = keymap.keys[p][k].actions[Trigger::Press];
            a.type        = ActionType::Key;
            a.u.key.usage = usages[k];
        }
    }
}

auto blob_default_settings(Settings& settings) -> void {
    settings = Settings();
}
} // namespace freex
