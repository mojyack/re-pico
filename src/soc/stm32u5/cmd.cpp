#include <cmd/cmd.hpp>
#include <console.hpp>
#include <coop/promise.hpp>
#include <noxx/array.hpp>

#include "hw/dbgmcu.hpp"

#include <noxx/assert.hpp>

namespace cmd {
namespace {
auto version(Args /*args*/) -> coop::Async<bool> {
    constexpr auto error_value = false;

    const auto id  = hw::dbgmcu::IDCode::DeviceID.extract(DBGMCU_REGS.idcode);
    const auto rev = hw::dbgmcu::IDCode::Revision.extract(DBGMCU_REGS.idcode);
    co_ensure(co_await con.printf<"idcode 0x{04x} revision 0x{04x}\n">(id, rev));
    co_return true;
}

const auto commands = noxx::to_array<Command>({
    {"version", "  version           print dbgmcu versions\n", version},
});
} // namespace

const auto soc_table = Table(commands);
} // namespace cmd
