#include <console.hpp>
#include <coop/ext-event.hpp>
#include <coop/promise.hpp>

#include <noxx/assert.hpp>

namespace console {
auto Console::print_blocking(noxx::StringView str) -> void {
    while(str.size() != 0) {
        const auto nl  = str.find("\n");
        const auto run = nl < 0 ? str : str.substr(0, nl);
        if(run.size() != 0) {
            serial::write_blocking(write, run);
        }
        if(nl < 0) {
            break;
        }
        serial::write_blocking(write, {(const u8*)"\r\n", 2});
        str = str.substr(nl + 1);
    }
}

auto Console::print(noxx::StringView str) -> coop::Async<void> {
    while(str.size() != 0) {
        const auto nl  = str.find("\n");
        const auto run = nl < 0 ? str : str.substr(0, nl);
        if(run.size() != 0) {
            co_await serial::write_all(write, *write_event, run);
        }
        if(nl < 0) {
            break;
        }
        co_await serial::write_all(write, *write_event, {(const u8*)"\r\n", 2});
        str = str.substr(nl + 1);
    }
}

auto Console::read_line() -> coop::Async<noxx::Optional<noxx::String>> {
    constexpr auto error_value = noxx::nullopt;

    auto line = noxx::String();
loop:
    co_ensure(co_await coop::wait_for_event(*read_event) == coop::EventResult::Ok);
    auto c = u8();
    co_ensure(read({&c, 1}) == 1);
    switch(c) {
    case '\r':
    case '\n':
        co_await serial::write_all(write, *write_event, {&c, 1});
        co_return line;
    case '\b':
        if(line.size() > 0) {
            co_await print("\b \b");
            line.resize(line.size() - 1);
        }
        break;
    default:
        co_await serial::write_all(write, *write_event, {&c, 1});
        line.append(c);
        break;
    }
    goto loop;
}
} // namespace console
