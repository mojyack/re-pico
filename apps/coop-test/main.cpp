// coop check for a new soc (see app.mk), the trace goes to noxx::console_out
#include <app.hpp>
#include <coop/ext-event.hpp>
#include <coop/promise.hpp>
#include <coop/runner.hpp>
#include <coop/timer.hpp>
#include <noxx/array.hpp>
#include <noxx/platform.hpp>

namespace {
auto put(const char c) -> void {
    const auto str = noxx::to_array<char>({c, '\0'});
    noxx::console_out(str.data);
}

struct Flag : coop::ExtEvent {
    bool set = false;

    auto available() const -> bool override {
        return set;
    }
};

auto child(const int n) -> coop::Async<int> {
    co_await coop::sleep_us(5);
    co_return n * 2;
}

auto task_a(Flag& flag) -> coop::Async<bool> {
    for(auto i = 0; i < 3; i += 1) {
        put('a' + i);
        co_await coop::sleep_us(10);
    }
    const auto v = co_await child(21);
    put(v == 42 ? 'K' : 'X');
    flag.set = true;
    co_return true;
}

auto task_b(Flag& flag) -> coop::Async<bool> {
    for(auto i = 0; i < 3; i += 1) {
        put('0' + i);
        co_await coop::sleep_us(10);
    }
    co_await coop::wait_for_event(flag);
    put('E');
    co_return true;
}

// the mem functions (the rom's on ac636n) through noxx
auto check_mem() -> bool {
    auto a = noxx::Array<u8, 37>::uninit();
    auto b = noxx::Array<u8, 37>::uninit();
    noxx::memset(a.data, 0x5a, a.size());
    for(auto i = 0u; i < b.size(); i += 1) {
        b[i] = u8(i);
    }
    noxx::memcpy(a.data + 1, b.data, 35);
    return a[0] == 0x5a && a[36] == 0x5a && noxx::memcmp(a.data + 1, b.data, 35) == 0 && noxx::memcmp(a.data, b.data, 2) > 0 &&
           noxx::strlen("coop") == 4;
}
} // namespace

auto app_main() -> void {
    auto flag = Flag();
    {
        auto runner = coop::Runner();
        runner.push_task(task_a(flag));
        runner.push_task(task_b(flag));
        if(!runner.run()) {
            noxx::console_out(" runner failed");
        }
    }
    noxx::console_out("\n");
    noxx::console_out(check_mem() ? "mem ok\n" : "mem failed\n");
}
