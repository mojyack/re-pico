// interactive console over the uart (or usb cdc when configured)
#include <app.hpp>
#include <cmd/cmd.hpp>
#include <console-io.hpp>
#include <coop/promise.hpp>
#include <coop/runner.hpp>
#include <coop/task-handle.hpp>
#include <noxx/array.hpp>
#include <split.hpp>
#if CONFIG_USB_CDC
#include <coop/ext-event.hpp>
#include <hal/usb.hpp>
#endif

#include <noxx/assert.hpp>

namespace {
#if CONFIG_USB_CDC
auto con_cmd(const cmd::Args args) -> coop::Async<bool> {
    constexpr auto error_value = false;

    co_ensure(args.size() == 2, "usage: con uart|acm");
    if(args[1] == "uart") {
        console::attach_uart(con);
    } else if(args[1] == "acm") {
        console::attach_usb(con);
    } else {
        co_ensure(co_await con.printf<"invalid console device '{}'\n">(args[1]));
    }
    co_return true;
}

const auto shell_commands = noxx::to_array<cmd::Command>({
    {"con", "  con uart|acm      switch console device\n", con_cmd},
});
const auto shell_table    = cmd::Table(shell_commands);
#endif

// pointers, to keep this constant-initialized
const auto tables = noxx::to_array<const cmd::Table*>({
#if CONFIG_USB_CDC
    &shell_table,
#endif
    &cmd::core_table,
    &cmd::soc_table,
#if CONFIG_HALOW
    &cmd::halow_table,
    &cmd::net_table,
#endif
});

auto print_help() -> coop::Async<void> {
    co_await con.print("commands:\n"
                       "  help              print this message\n");
    for(const auto table : tables.data) {
        for(auto i = usize(0); i < table->size(); i += 1) {
            co_await con.print((*table)[i].help);
        }
    }
}

auto handle_command(const noxx::StringView line) -> coop::Async<bool> {
    constexpr auto error_value = false;

    co_unwrap(elms, split(line, " "));
    if(elms.size() == 0) {
        co_return true;
    }
    if(elms[0] == "help") {
        co_await print_help();
        co_return true;
    }
    for(const auto table : tables.data) {
        for(auto i = usize(0); i < table->size(); i += 1) {
            const auto& command = (*table)[i];
            if(elms[0] == command.name) {
                co_return co_await command.handler(elms);
            }
        }
    }
    co_ensure(co_await con.printf<"invalid command '{}': try help\n">(elms[0]));
    co_return true;
}

auto console_task = coop::TaskHandle();

auto console_task_main() -> coop::Async<bool> {
    constexpr auto error_value = false;
loop:
    co_await con.print("% ");
    co_unwrap(line, co_await con.read_line());
    co_await con.print("\n");
    if(line.size() == 0) {
        goto loop;
    }
    co_await handle_command(line);
    goto loop;
    co_return true;
}

#if CONFIG_USB_CDC
// move the console to the usb cdc while the host has it configured
auto usb_monitor_task_main() -> coop::Async<bool> {
    while(true) {
        co_await coop::wait_for_event(usb::control_event);
        const auto e = usb::pop_event();
        if(e != usb::Event::Configured && e != usb::Event::Deconfigured) {
            continue;
        }

        console_task.cancel();
        if(e == usb::Event::Configured) {
            console::attach_usb(con);
        } else {
            console::attach_uart(con);
        }
        (co_await coop::reveal_runner())->push_task(console_task_main(), &console_task);
    }
    co_return true;
}
#endif
} // namespace

auto app_main() -> void {
    auto runner = coop::Runner();
    runner.push_task(console_task_main(), &console_task);
#if CONFIG_USB_CDC
    runner.push_task(usb_monitor_task_main());
#endif
    runner.run();
}
