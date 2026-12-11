#include <coop/promise.hpp>
#include <coop/runner.hpp>
#include <coop/timer.hpp>
#include <halow/connect.hpp>
#include <halow/netif.hpp>
#include <net/arp.hpp>
#include <net/dhcp.hpp>
#include <net/icmp.hpp>
#include <net/ip.hpp>
#include <net/stack.hpp>
#include <net/tcp.hpp>
#include <noxx/array.hpp>
#include <noxx/charconv.hpp>

#include "../console.hpp"
#include "cmd.hpp"

#include <noxx/assert.hpp>

namespace cmd {
namespace {
auto netstack      = ::net::Stack();
auto dhcp_client   = ::net::dhcp::Client();
auto tcp_conn      = ::net::tcp::Conn(); // console-managed outbound connection
auto tcp_echo_conn = ::net::tcp::Conn(); // owned by tcp_echo_task

// icmp echo reply sink for `net ping`; runs in link_task context, so blocking i/o
auto on_ping_reply(::net::Stack& /*self*/, const ::net::IPv4Addr src, const u16 /*id*/, const u16 seq, const noxx::Span<const u8> data) -> void {
    con.printf_blocking<"ping reply from {}: seq={} {} bytes\n">(src, seq, data.size());
}

// serve one tcp connection at a time, echoing everything back
auto tcp_echo_task(::net::Stack& stack, const u16 port) -> coop::Async<void> {
#define error_value
    while(true) {
        // a prior connection may linger in time-wait until tick() reaps it
        while(tcp_echo_conn.state != ::net::tcp::State::Closed) {
            co_await coop::sleep_ms(500);
        }
        co_ensure(tcp_echo_conn.listen(stack, port));
        co_ensure(co_await tcp_echo_conn.accept(stack));
        co_await con.printf<"tcp: accepted from {}:{}\n">(tcp_echo_conn.remote_addr, tcp_echo_conn.remote_port);
        auto buf = noxx::Array<u8, 512>();
        while(true) {
            const auto count = co_await tcp_echo_conn.recv(stack, buf);
            if(!count || *count == 0) {
                break;
            }
            if(!co_await tcp_echo_conn.send(stack, {buf.data, *count})) {
                break;
            }
        }
        co_await tcp_echo_conn.close(stack);
        co_await con.print("tcp: connection closed\n");
    }
#undef error_value
}

auto net_cmd(const Args elms) -> coop::Async<bool> {
    constexpr auto error_value = false;

    co_ensure(elms.size() >= 2, "usage: net <up|ip|dhcp|ping|arp>");
    if(elms[1] == "up") {
        co_ensure(halow::link_status().up, "not connected");
        // attaching the stack makes link_task deliver rx frames to it
        netstack.init(halow::netif);
        const auto runner = co_await coop::reveal_runner();
        co_ensure(runner->push_task(netstack.timer_task()));
        co_ensure(co_await con.printf<"net up on {}\n">(halow::netif.get_mac_addr()));
    } else if(elms[1] == "ip") {
        co_ensure(elms.size() >= 3, "usage: net ip <addr> [netmask [gateway]]");
        co_unwrap(addr, net::parse_ip(elms[2]));
        netstack.addr = addr;
        auto netmask  = net::IPv4Addr{255, 255, 255, 0};
        if(elms.size() >= 4) {
            co_unwrap(m, net::parse_ip(elms[3]));
            netmask = m;
        }
        netstack.netmask = netmask;
        if(elms.size() >= 5) {
            co_unwrap(gw, net::parse_ip(elms[4]));
            netstack.gateway = gw;
        }
        const auto& a = netstack.addr;
        const auto& n = netstack.netmask;
        co_ensure(co_await con.printf<"ip {} netmask {}\n">(a, n));
    } else if(elms[1] == "dhcp") {
        co_ensure(netstack.netif != nullptr, "run net up first");
        if(dhcp_client.state == net::dhcp::State::Idle) {
            const auto runner = co_await coop::reveal_runner();
            co_ensure(runner->push_task(dhcp_client.task(netstack)));
            co_await con.print("dhcp started\n");
        } else {
            co_ensure(co_await con.printf<"dhcp state={} addr={} lease={}s\n">(u8(dhcp_client.state), netstack.addr, dhcp_client.lease.lease_s));
        }
    } else if(elms[1] == "ping") {
        co_ensure(netstack.netif->is_up(), "run net up first");
        co_ensure(elms.size() >= 3, "usage: net ping <addr> [count]");
        co_unwrap(target, net::parse_ip(elms[2]));
        auto count = u32(4);
        if(elms.size() >= 4) {
            co_unwrap(v, noxx::from_chars<u32>(elms[3]));
            count = v;
        }
        netstack.on_icmp_echo_reply = on_ping_reply;
        for(auto i = u32(0); i < count; i += 1) {
            if(!co_await net::icmp::send_echo(netstack, target, 0xbeef, u16(i), 32)) {
                co_await con.print("ping: send failed\n");
            }
            co_await coop::sleep_ms(1000);
        }
    } else if(elms[1] == "arp") {
        if(elms.size() >= 3) {
            // broadcast a who-has; the reply lands in the table
            co_ensure(netstack.netif != nullptr, "run net up first");
            co_unwrap(ip, net::parse_ip(elms[2]));
            co_ensure(co_await net::arp::request(netstack, ip));
            co_await con.print("arp request sent\n");
        } else {
            for(auto& e : netstack.arp.entries.data) {
                if(e.state == net::arp::State::Free) {
                    continue;
                }
                co_ensure(co_await con.printf<"{} -> {} {}\n">(e.ip, e.mac, e.state == net::arp::State::Resolved ? "resolved" : "pending"));
            }
        }
    } else if(elms[1] == "tcp") {
        co_ensure(netstack.netif != nullptr, "run net up first");
        co_ensure(elms.size() >= 3, "usage: net tcp <echo|send>");
        if(elms[2] == "echo") {
            co_ensure(elms.size() >= 4, "usage: net tcp echo <port>");
            co_unwrap(port, noxx::from_chars<u16>(elms[3]));
            const auto runner = co_await coop::reveal_runner();
            co_ensure(runner->push_task(tcp_echo_task(netstack, port)));
            co_ensure(co_await con.printf<"tcp echo server on port {}\n">(port));
        } else if(elms[2] == "send") {
            co_ensure(elms.size() >= 6, "usage: net tcp send <addr> <port> <text>");
            co_unwrap(addr, net::parse_ip(elms[3]));
            co_unwrap(port, noxx::from_chars<u16>(elms[4]));
            co_ensure(tcp_conn.state == net::tcp::State::Closed, "connection in use (time-wait?)");
            co_ensure(co_await tcp_conn.connect(netstack, addr, port), "connect failed");
            co_ensure(co_await con.printf<"connected from port {}\n">(tcp_conn.local_port));
            do {
#pragma push_macro("error_act")
#define error_act break
                ensure(co_await tcp_conn.send(netstack, elms[5]));
                ensure(co_await tcp_conn.send(netstack, {(const u8*)"\n", 1}));
                auto       buf = noxx::Array<u8, 256>();
                const auto got = co_await tcp_conn.recv(netstack, {buf.data, buf.size() - 1});
                if(got && *got > 0) {
                    buf[*got] = 0;
                    co_await con.print((const char*)buf.data);
                }
#pragma pop_macro("error_act")
            } while(0);
            co_await tcp_conn.close(netstack);
            co_await con.print("closed\n");
        } else {
            co_ensure(false, "usage: net tcp <echo|send>");
        }
    } else {
        co_ensure(false, "usage: net <up|ip|dhcp|ping|arp|tcp>");
    }
    co_return true;
}

const Command commands[] = {
    {"net", R"(  net ...           network utilities
    net up                           bring the ip stack up over the halow link
    net ip <addr> [mask [gw]]        configure the ip address
    net dhcp                         acquire an address over dhcp (or print the lease)
    net ping <addr> [count]          send icmp echo requests
    net arp [ipv4]                   broadcast a who-has, or print the arp table
    net tcp echo <port>              start a tcp echo server
    net tcp send <addr> <port> <text>  connect, send a line, print the reply
)",
     net_cmd},
};
} // namespace

const Table net_table = {commands, sizeof(commands) / sizeof(commands[0])};
} // namespace cmd
