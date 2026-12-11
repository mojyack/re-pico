// console command tables
#pragma once
#include <coop/generator.hpp>
#include <noxx/span.hpp>
#include <noxx/string-view.hpp>

namespace cmd {
// args[0] is the command name
using Args = noxx::Span<const noxx::StringView>;

struct Command {
    const char* name;
    const char* help; // help lines, "  name ...  description\n"
    auto (*handler)(Args args) -> coop::Async<bool>;
};

using Table = noxx::Span<const Command>;

// each table is defined only when its feature is enabled
extern const Table core_table;  // cmd/core.cpp
extern const Table soc_table;   // soc/<soc>/cmd.cpp
extern const Table halow_table; // cmd/halow.cpp (CONFIG_HALOW)
extern const Table net_table;   // cmd/net.cpp (CONFIG_HALOW, over the halow link)
} // namespace cmd
