// freex's flash access (freex::Store) for the stores of the keyboard (config, state, ble): only their sectors
#include <freex/store.hpp>
#include <noxx/array.hpp>

#include "../../src/soc/ac636n/hal/flash.hpp"

namespace freex::platform {
namespace {
auto allowed(const u32 addr, const usize size) -> bool {
    constexpr auto sectors = noxx::to_array<u32>({CONFIG_KB_CONFIG_SECTOR_A, CONFIG_KB_CONFIG_SECTOR_B, CONFIG_KB_STATE_SECTOR_A, CONFIG_KB_STATE_SECTOR_B,
                                                  CONFIG_KB_BLE_SECTOR_A, CONFIG_KB_BLE_SECTOR_B});
    for(const auto s : sectors.data) {
        if(addr >= s && size <= store_sector && addr - s <= store_sector - size) {
            return true;
        }
    }
    return false;
}
} // namespace

auto flash_read(const u32 addr, const noxx::Span<u8> buf) -> bool {
    if(!allowed(addr, buf.size())) {
        return false;
    }
    flash::read(addr, buf.data, buf.size());
    return true;
}

auto flash_erase(const u32 addr) -> bool {
    return allowed(addr, store_sector) && addr % store_sector == 0 && flash::erase_sector(addr);
}

auto flash_write(const u32 addr, const noxx::Span<const u8> data) -> bool {
    return allowed(addr, data.size()) && flash::program(addr, data.data, data.size());
}
} // namespace freex::platform
