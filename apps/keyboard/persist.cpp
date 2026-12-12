// the small state in its own a/b store (freex::Store in CONFIG_KB_STATE_SECTOR_A / B): the profile of
// each host slot, the brightness b and k, the body colour. stored a few seconds after the last change
// (each save erases a sector), at once for the body colour, and before a reboot.
//
// record data: u8 version (1), u8 profile per host slot (host_count), u8 b, u8 k, u8 body colour,
// u8 ble slot (P6). longer data of a later version is accepted, its first bytes are read.
#include <noxx/array.hpp>

#include "../../src/soc/ac636n/print.hpp"
#include "keyboard.hpp"

namespace kb::persist {
namespace {
constexpr auto version   = u8(1);
constexpr auto save_ms   = u32(3000);
constexpr auto data_size = usize(1 + host_count + 4);

struct Offset {
    enum : u8 {
        Version  = 0,
        Profiles = 1,
        Bright   = Profiles + host_count,
        KeyBright,
        Body,
        BleSlot,
    };
};

auto store      = freex::Store();
auto stored     = noxx::Array<u8, data_size>(); // what the store holds (all 0: nothing)
auto dirty      = false;
auto changed_ms = u32(0);

auto gather() -> noxx::Array<u8, data_size> {
    auto d             = noxx::Array<u8, data_size>();
    d[Offset::Version] = version;
    for(auto i = 0; i < host_count; i += 1) {
        d[Offset::Profiles + i] = host_profiles[i];
    }
    d[Offset::Bright]    = lights.brightness;
    d[Offset::KeyBright] = lights.key_brightness;
    d[Offset::Body]      = body;
    d[Offset::BleSlot]   = ble_slot;
    return d;
}

auto save() -> bool {
    dirty        = false;
    const auto d = gather();
    if(noxx::memcmp(d.data, stored.data, data_size) == 0) {
        return true;
    }
    if(!store.save(d)) {
        print<"state: save failed\n">();
        return false;
    }
    stored = d;
    return true;
}
} // namespace

auto init() -> void {
    store.init(CONFIG_KB_STATE_SECTOR_A, CONFIG_KB_STATE_SECTOR_B);
    // the config's staging buffer is free at start-up (store_max_data bytes)
    auto&      buf = config.staging;
    const auto n   = store.load(buf.data, [](const noxx::Span<const u8> data) {
        return data.size() >= data_size && data[Offset::Version] >= version;
    });
    if(n == 0) {
        print<"state: none stored\n">();
        return;
    }
    noxx::memcpy(stored.data, buf.data, data_size);
    for(auto i = 0; i < host_count; i += 1) {
        const auto p     = stored[Offset::Profiles + i];
        host_profiles[i] = p < freex::engine_profiles ? p : 0;
    }
    if(stored[Offset::Bright] != 0) {
        lights.brightness = stored[Offset::Bright];
    }
    if(stored[Offset::KeyBright] != 0) {
        lights.key_brightness = stored[Offset::KeyBright];
    }
    body     = stored[Offset::Body];
    ble_slot = stored[Offset::BleSlot] < ble_slots ? stored[Offset::BleSlot] : 0;
    print<"state: sequence {}\n">(store.sequence);
}

auto changed(const u32 now) -> void {
    dirty      = true;
    changed_ms = now;
}

auto tick(const u32 now) -> void {
    if(dirty && now - changed_ms >= save_ms) {
        save();
    }
}

auto flush() -> bool {
    return !dirty || save();
}

auto save_now() -> bool {
    return save();
}

auto stored_profiles() -> noxx::Span<const u8> {
    return {stored.data + Offset::Profiles, host_count};
}
} // namespace kb::persist
