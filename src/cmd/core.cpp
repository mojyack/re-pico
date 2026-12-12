#include <coop/promise.hpp>
#include <coop/runner.hpp>
#include <hal/system.hpp>
#include <noxx/array.hpp>
#include <noxx/malloc.hpp>

#include "../console.hpp"
#include "cmd.hpp"

#include <noxx/assert.hpp>

namespace cmd {
namespace {
auto dump_task_tree(const coop::Task& task, const int indent = 0) -> void {
    for(auto i = 0; i < indent; i += 1) {
        con.print_blocking(" ");
    }
    con.printf_blocking<"- task={} parent={} wait={} zombie={}\n">((void*)&task, (void*)task.parent, int(task.wait_kind), task.zombie);
    for(auto child = task.first_child; child != nullptr; child = child->next_sibling) {
        dump_task_tree(*child, indent + 2);
    }
}

auto reboot(Args /*args*/) -> coop::Async<bool> {
    sys::reboot();
}

auto ps(Args /*args*/) -> coop::Async<bool> {
    dump_task_tree((co_await coop::reveal_runner())->root);
    co_return true;
}

auto mem(Args /*args*/) -> coop::Async<bool> {
    constexpr auto error_value = false;

    noxx::heap_walk(nullptr, [](void*, const void* addr, const usize size, const bool is_free) {
        con.printf_blocking<"  {} {} bytes {}\n">(addr, size, is_free ? "free" : "used");
    });
    const auto stats = noxx::heap_stats();
    co_ensure(co_await con.printf<"used {} bytes ({} chunks), free {} bytes ({} chunks), largest free {} bytes\n">(
        stats.used, stats.used_chunks, stats.free, stats.free_chunks, stats.largest_free));
    co_return true;
}

const auto commands = noxx::to_array<Command>({
    {"reboot", "  reboot            reboot the board\n", reboot},
    {"ps", "  ps                print process tree\n", ps},
    {"mem", "  mem               dump heap chunks and usage\n", mem},
});
} // namespace

const auto core_table = Table(commands);
} // namespace cmd
