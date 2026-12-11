#include "hid.hpp"

namespace freex {
namespace {
auto slot_find(const noxx::Span<HidSlot> slots, const u16 usage) -> HidSlot* {
    for(auto i = usize(0); i < slots.size(); i += 1) {
        if(slots[i].count != 0 && slots[i].usage == usage) {
            return &slots[i];
        }
    }
    return nullptr;
}

// returns true if the set of usages changed
auto slot_release(const noxx::Span<HidSlot> slots, const u16 usage) -> bool {
    const auto slot = slot_find(slots, usage);
    if(slot == nullptr) {
        return false; // dropped at press time, or never pressed
    }
    slot->count -= 1;
    if(slot->count != 0) {
        return false;
    }
    // close the hole: keep the press order
    for(auto i = usize(slot - slots.data); i + 1 < slots.size(); i += 1) {
        slots[i] = slots[i + 1];
    }
    slots[slots.size() - 1] = HidSlot();
    return true;
}

auto count_mask(const noxx::Span<const u8> counts) -> u8 {
    auto mask = u8(0);
    for(auto i = usize(0); i < counts.size(); i += 1) {
        if(counts[i] != 0) {
            mask |= u8(1 << i);
        }
    }
    return mask;
}

// returns true if the mask changed
auto count_edge(const noxx::Span<u8> counts, const u8 mask, const bool down) -> bool {
    const auto old_mask = count_mask(counts);
    for(auto i = usize(0); i < counts.size(); i += 1) {
        if(!(mask & (1 << i))) {
            continue;
        }
        if(down && counts[i] < 0xff) {
            counts[i] += 1;
        } else if(!down && counts[i] != 0) {
            counts[i] -= 1;
        }
    }
    return count_mask(counts) != old_mask;
}

auto clamp_abs(const u16 v) -> u16 {
    return v > hid_abs_max ? hid_abs_max : v;
}
} // namespace

auto Hid::slot_press(const noxx::Span<HidSlot> slots, const u16 usage) -> bool {
    if(const auto slot = slot_find(slots, usage); slot != nullptr) {
        if(slot->count < 0xff) {
            slot->count += 1;
        }
        return false;
    }
    for(auto i = usize(0); i < slots.size(); i += 1) {
        if(slots[i].count == 0) {
            slots[i] = {usage, 1};
            return true;
        }
    }
    dropped += 1;
    return false;
}

auto Hid::modifier_mask() const -> u8 {
    return count_mask(modifier_count);
}

auto Hid::button_mask() const -> u8 {
    return count_mask(button_count);
}

auto Hid::abs_button_mask() const -> u8 {
    return count_mask(abs_button_count);
}

auto Hid::keyboard_report() const -> noxx::Array<u8, hid_keyboard_size> {
    auto out = noxx::Array<u8, hid_keyboard_size>();
    out[0]   = modifier_mask();
    out[1]   = 0;
    for(auto i = 0; i < hid_keys; i += 1) {
        out[2 + i] = u8(keys[i].usage);
    }
    return out;
}

auto Hid::consumer_report() const -> noxx::Array<u8, hid_consumer_size> {
    auto usage = u16(0);
    for(auto i = 0; i < hid_consumers; i += 1) {
        if(consumers[i].count != 0) {
            usage = consumers[i].usage; // the newest held one
        }
    }
    return {u8(usage), u8(usage >> 8)};
}

auto Hid::send(const u8 id, const noxx::Span<const u8> report, const bool state) -> void {
    if(platform::hid_send(id, report)) {
        pending &= u8(~(1 << id));
    } else {
        lost += 1;
        if(state) {
            pending |= u8(1 << id);
        }
    }
}

auto Hid::send_keyboard() -> void {
    send(HidReport::Keyboard, keyboard_report(), true);
}

auto Hid::send_consumer() -> void {
    send(HidReport::Consumer, consumer_report(), true);
}

// a report with movement is not repeated when lost (the movement would be applied late); a lost
// button change is
auto Hid::send_mouse(const i16 dx, const i16 dy, const i8 wheel, const i8 pan) -> void {
    const auto report = noxx::Array<u8, hid_mouse_size>{
        button_mask(),
        u8(dx),
        u8(u16(dx) >> 8),
        u8(dy),
        u8(u16(dy) >> 8),
        u8(wheel),
        u8(pan),
    };
    const auto state = dx == 0 && dy == 0 && wheel == 0 && pan == 0;
    if(!state && (pending & (1 << HidReport::Mouse))) {
        // a lost button change is still pending: this report carries the buttons too
        pending &= u8(~(1 << HidReport::Mouse));
        send(HidReport::Mouse, report, true);
        return;
    }
    send(HidReport::Mouse, report, state);
}

auto Hid::send_absolute() -> void {
    const auto report = noxx::Array<u8, hid_absolute_size>{
        abs_button_mask(),
        u8(abs_x),
        u8(abs_x >> 8),
        u8(abs_y),
        u8(abs_y >> 8),
    };
    send(HidReport::Absolute, report, true);
}

auto Hid::send_touch() -> void {
    const auto tip    = touch_count != 0;
    const auto report = noxx::Array<u8, hid_touch_size>{
        u8(tip ? 0x01 : 0x00), // tip switch
        0,                     // contact id
        u8(touch_x),
        u8(touch_x >> 8),
        u8(touch_y),
        u8(touch_y >> 8),
        1, // contact count: the lifting contact is reported too
    };
    send(HidReport::Touch, report, true);
}

auto Hid::key(u8 usage, u8 modifiers, const bool down) -> void {
    // modifier usages given as usages are modifier bits
    if(usage >= hid_usage_left_ctrl && usage <= hid_usage_left_ctrl + 7) {
        modifiers |= u8(1 << (usage - hid_usage_left_ctrl));
        usage = 0;
    }
    auto changed = count_edge(modifier_count, modifiers, down);
    if(usage != 0) {
        changed |= down ? slot_press(keys, usage) : slot_release(keys, usage);
    }
    if(changed) {
        send_keyboard();
    }
}

auto Hid::consumer(const u16 usage, const bool down) -> void {
    if(usage == 0) {
        return;
    }
    const auto before = consumer_report();
    if(down) {
        slot_press(consumers, usage);
    } else {
        slot_release(consumers, usage);
    }
    if(!(consumer_report() == before)) {
        send_consumer();
    }
}

auto Hid::buttons(const u8 mask, const bool down) -> void {
    if(count_edge(button_count, mask, down)) {
        send_mouse(0, 0, 0, 0);
    }
}

auto Hid::move(const i16 dx, const i16 dy, const i8 wheel, const i8 pan) -> void {
    if(dx == 0 && dy == 0 && wheel == 0 && pan == 0) {
        return;
    }
    send_mouse(dx, dy, wheel, pan);
}

auto Hid::abs_move(u16 x, u16 y) -> void {
    x = clamp_abs(x);
    y = clamp_abs(y);
    if(x == abs_x && y == abs_y) {
        return;
    }
    abs_x = x;
    abs_y = y;
    send_absolute();
}

auto Hid::abs_buttons(const u8 mask, const bool down) -> void {
    if(count_edge(abs_button_count, mask, down)) {
        send_absolute();
    }
}

auto Hid::touch(const bool down, const u16 x, const u16 y) -> void {
    if(down) {
        if(touch_count == 0xff) {
            return;
        }
        touch_count += 1;
        const auto moved = clamp_abs(x) != touch_x || clamp_abs(y) != touch_y;
        touch_x          = clamp_abs(x);
        touch_y          = clamp_abs(y);
        if(touch_count == 1 || moved) {
            send_touch();
        }
    } else if(touch_count != 0) {
        touch_count -= 1;
        if(touch_count == 0) {
            send_touch();
        }
    }
}

auto Hid::touch_move(u16 x, u16 y) -> void {
    x = clamp_abs(x);
    y = clamp_abs(y);
    if(touch_count == 0 || (x == touch_x && y == touch_y)) {
        return;
    }
    touch_x = x;
    touch_y = y;
    send_touch();
}

auto Hid::release_all() -> void {
    const auto keyboard = modifier_mask() != 0 || keys[0].count != 0;
    const auto consumer = consumers[0].count != 0;
    const auto mouse    = button_mask() != 0;
    const auto absolute = abs_button_mask() != 0;
    const auto touch    = touch_count != 0;
    modifier_count      = {};
    keys                = {};
    consumers           = {};
    button_count        = {};
    abs_button_count    = {};
    touch_count         = 0;
    if(keyboard) {
        send_keyboard();
    }
    if(consumer) {
        send_consumer();
    }
    if(mouse) {
        send_mouse(0, 0, 0, 0);
    }
    if(absolute) {
        send_absolute();
    }
    if(touch) {
        send_touch();
    }
}

auto Hid::flush() -> bool {
    const auto bits = pending;
    if(bits & (1 << HidReport::Keyboard)) {
        send_keyboard();
    }
    if(bits & (1 << HidReport::Consumer)) {
        send_consumer();
    }
    if(bits & (1 << HidReport::Mouse)) {
        send_mouse(0, 0, 0, 0);
    }
    if(bits & (1 << HidReport::Absolute)) {
        send_absolute();
    }
    if(bits & (1 << HidReport::Touch)) {
        send_touch();
    }
    return pending == 0;
}
} // namespace freex
