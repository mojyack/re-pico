#include <coop/promise.hpp>
#include <coop/timer.hpp>
#include <inflate.hpp>
#include <noxx/unique-ptr.hpp>

#include "firmware.hpp"
#include "halow.hpp"

#include <noxx/assert.hpp>

namespace halow {
namespace {
// mm8108 firmware-boot registers (ref morse_driver/mm8108/mm8108.c)
constexpr auto reg_manifest_ptr = u32(0x00002d40);
constexpr auto reg_aon          = u32(0x00002114); // 2 words cleared before boot
constexpr auto reg_aon_count    = u32(2);
constexpr auto reg_aon_latch    = u32(0x00405020);
constexpr auto reg_aon_mask     = u32(0x1);
constexpr auto reg_msi          = u32(0x00004100); // message signalled interrupt
constexpr auto reg_msi_host_int = u32(0x1);

// host_table field offsets (ref morse_driver/hw.h struct host_table)
constexpr auto host_tbl_magic      = u32(0);
constexpr auto host_tbl_fw_version = u32(4);
constexpr auto host_magic          = u32(0xDEADBEEF); // at host_tbl_magic once booted

// latch the always-on register writes into the chip (ref morse_hw_toggle_aon_latch)
auto toggle_aon_latch() -> coop::Async<bool> {
    constexpr auto error_value = false;

    co_unwrap(latch, read_u32(reg_aon_latch));
    co_ensure(write_u32(reg_aon_latch, latch & ~reg_aon_mask));
    co_await coop::sleep_ms(5);
    co_ensure(write_u32(reg_aon_latch, latch | reg_aon_mask));
    co_await coop::sleep_ms(5);
    co_ensure(write_u32(reg_aon_latch, latch & ~reg_aon_mask));
    co_await coop::sleep_ms(5);
    co_return true;
}

// clear always-on state then kick the firmware CPU (ref morse_firmware_trigger)
auto firmware_trigger() -> coop::Async<bool> {
    constexpr auto error_value = false;

    for(auto i = u32(0); i < reg_aon_count; i += 1) {
        co_ensure(write_u32(reg_aon + i * 4, 0));
    }
    co_ensure(co_await toggle_aon_latch());
    co_ensure(write_u32(reg_msi, reg_msi_host_int));
    co_await coop::sleep_ms(5);
    co_return true;
}

// inflate and upload the fw and bcf segments
auto load_segments(const FwStore& store) -> bool {
    constexpr auto error_value = false;

    for(auto i = u32(0); i < store.fw_segments_count + store.bcf_segments_count; i += 1) {
        const auto& seg = store.segments()[i];
        const auto  buf = noxx::make_unique_array<u8>(seg.orig_len);
        ensure(buf);
        ensure(inflate({store.blob() + seg.offset, seg.comp_len}, {buf.get(), seg.orig_len}));
        ensure(write_multi(seg.addr, buf.get(), seg.orig_len));
    }
    return true;
}
} // namespace

auto fw_store = (const FwStore*)(nullptr);

auto load_firmware(const FwStore& store) -> coop::Async<noxx::Optional<FirmwareInfo>> {
    constexpr auto error_value = noxx::nullopt;

    co_ensure(store.magic == FwStore::magic_value, "fw store magic mismatch, not flashed?");
    fw_store = &store;

    // cleared to see the firmware publish the pointer
    co_ensure(write_u32(reg_manifest_ptr, 0));

    // segments ship as independent raw-DEFLATE streams, inflated on the fly
    co_ensure(load_segments(store));

    co_ensure(co_await firmware_trigger());

    // poll for the firmware to publish its host table pointer (up to ~1.5s)
    for(auto i = u32(0); i < 300; i += 1) {
        co_unwrap(ptr, read_u32(reg_manifest_ptr));
        if(ptr != 0) {
            co_unwrap(magic, read_u32(ptr + host_tbl_magic));
            co_ensure(magic == host_magic, "host table magic mismatch, firmware did not boot");
            co_unwrap(version, read_u32(ptr + host_tbl_fw_version));
            co_return FirmwareInfo{ptr, version};
        }
        co_await coop::sleep_ms(5);
    }
    co_ensure(false, "no host table pointer, firmware did not boot");
}

auto host_table_ptr() -> noxx::Optional<u32> {
    constexpr auto error_value = noxx::nullopt;

    unwrap(ptr, read_u32(reg_manifest_ptr));
    ensure(ptr != 0, "firmware not booted");
    unwrap(magic, read_u32(ptr + host_tbl_magic));
    ensure(magic == host_magic, "host table magic mismatch");
    return u32(ptr);
}
} // namespace halow
