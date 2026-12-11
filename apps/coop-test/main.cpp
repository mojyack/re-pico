// coop check for a new soc (see app.mk), the trace goes to noxx::console_out
#include <app.hpp>
#include <coop/ext-event.hpp>
#include <coop/promise.hpp>
#include <coop/runner.hpp>
#include <coop/timer.hpp>
#include <noxx/platform.hpp>

namespace {
// virtual clock: every read advances it, a sleep jumps to the deadline
auto virtual_now = u64(0);

auto put(const char c) -> void {
    const char str[2] = {c, '\0'};
    noxx::console_out(str);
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
    u8 a[37];
    u8 b[37];
    noxx::memset(a, 0x5a, sizeof(a));
    for(auto i = 0u; i < sizeof(b); i += 1) {
        b[i] = u8(i);
    }
    noxx::memcpy(a + 1, b, 35);
    return a[0] == 0x5a && a[36] == 0x5a && noxx::memcmp(a + 1, b, 35) == 0 && noxx::memcmp(a, b, 2) > 0 &&
           noxx::strlen("coop") == 4;
}
} // namespace

namespace coop {
auto now_us() -> u64 {
    virtual_now += 1;
    return virtual_now;
}

auto idle(const u64 deadline) -> void {
    if(deadline != coop::time_infinite && virtual_now < deadline) {
        virtual_now = deadline;
    }
}
} // namespace coop

auto app_main() -> void {
    virtual_now = 0;
    auto flag   = Flag();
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
