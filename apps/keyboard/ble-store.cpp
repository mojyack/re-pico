// record data: u8 version (1), u8 flags (bit 0: trim), u8 band gap trim of the trim's measure, u8 0,
// u8 flash unique id[16] (of the trim's measure), bt_rf::Trim (27 bytes, the sdk's vm item 93),
// then (from 47 bytes on, may be missing) per slot: u8 valid, ble::host::Bond (39 bytes).
// longer data of a later version is accepted, its first bytes are read.
#include <freex/store.hpp>
#include <noxx/string.hpp>

#include "../../src/soc/ac636n/hal/adc.hpp"
#include "../../src/soc/ac636n/hal/flash.hpp"
#include "../../src/soc/ac636n/print.hpp"
#include "ble-store.hpp"

namespace kb::ble_store {
namespace {
constexpr auto version = u8(1);

struct [[gnu::packed]] SlotBond {
    u8              valid;
    ble::host::Bond bond;
};
static_assert(sizeof(SlotBond) == 40);

struct [[gnu::packed]] Record {
    u8          version;
    u8          flags;
    u8          vbg_trim;
    u8          reserved;
    u8          uid[flash::uid_size];
    bt_rf::Trim trim;
    SlotBond    bonds[slots];
};
constexpr auto min_size = usize(47); // without the bonds
static_assert(sizeof(Record) == min_size + 40 * slots);

struct Flag {
    enum : u8 {
        Trim = 1 << 0,
    };
};

auto store  = freex::Store();
auto stored = Record(); // what the store holds (all 0: nothing)

auto save(const Record& r) -> bool {
    if(!store.save({reinterpret_cast<const u8*>(&r), sizeof(r)})) {
        print<"ble store: save failed\n">();
        return false;
    }
    stored = r;
    return true;
}
} // namespace

auto init(u8* const buf) -> void {
    store.init(CONFIG_KB_BLE_SECTOR_A, CONFIG_KB_BLE_SECTOR_B);
    const auto n = store.load(buf, [](const noxx::Span<const u8> data) {
        return data.size() >= min_size && data[0] >= version;
    });
    if(n == 0) {
        print<"ble store: none stored\n">();
        return;
    }
    stored = Record();
    noxx::memcpy(&stored, buf, n < sizeof(Record) ? n : sizeof(Record));
    print<"ble store: sequence {} flags {02x}\n">(store.sequence, stored.flags);
}

auto rf_init(const int vbg_trim) -> const bt_rf::Trim& {
    adc::set_vbg_trim(vbg_trim < 0 ? 0 : u8(vbg_trim));
    auto uid = noxx::Array<u8, flash::uid_size>();
    flash::read_uid(uid.data);
    const auto valid = stored.flags & Flag::Trim && noxx::memcmp(stored.uid, uid.data, flash::uid_size) == 0 &&
                       (vbg_trim < 0 || stored.vbg_trim == vbg_trim);
    if(valid) {
        return bt_rf::init(&stored.trim);
    }
    print<"ble store: measuring the rf trims\n">();
    const auto& trim = bt_rf::init();
    if(vbg_trim >= 0) {
        auto r     = stored;
        r.version  = version;
        r.flags    = u8(r.flags | Flag::Trim);
        r.vbg_trim = u8(vbg_trim);
        noxx::memcpy(r.uid, uid.data, flash::uid_size);
        r.trim = trim;
        save(r);
    }
    return trim;
}

auto bond(const u8 slot) -> const ble::host::Bond* {
    return slot < slots && stored.bonds[slot].valid == 1 ? &stored.bonds[slot].bond : nullptr;
}

auto forget_bond(const u8 slot) -> bool {
    if(bond(slot) == nullptr) {
        return true;
    }
    auto r              = stored;
    r.bonds[slot].valid = 0;
    return save(r);
}

auto save_bond(const u8 slot, const ble::host::Bond& bond) -> bool {
    if(slot >= slots) {
        return false;
    }
    auto r              = stored;
    r.version           = version;
    r.bonds[slot].valid = 1;
    r.bonds[slot].bond  = bond;
    return save(r);
}
} // namespace kb::ble_store
