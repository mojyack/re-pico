#pragma once
#include <coop/promise.hpp>
#include <noxx/array.hpp>
#include <noxx/int.hpp>
#include <noxx/span.hpp>

#include "ip.hpp"
#include "mac-addr.hpp"
#include "packet.hpp"

// address resolution protocol over ethernet/ipv4 (rfc 826)
namespace net {
struct Stack;
} // namespace net

namespace net::arp {
// cache tuning
constexpr auto table_size        = usize(8);
constexpr auto resolved_ttl_ms   = u64(60'000); // resolved entry lifetime
constexpr auto retry_interval_ms = u64(1'000);  // pending re-request period
constexpr auto max_retries       = u32(3);      // give up after this many requests

struct Op {
    enum : u16 {
        Request = 1,
        Reply   = 2,
    };
};

// arp packet for the ethernet/ipv4 pair; multi-byte scalars are big-endian
struct Packet {
    u16      hw_type;
    u16      proto_type;
    u8       hw_len;
    u8       proto_len;
    u16      op;
    MacAddr  sender_mac;
    IPv4Addr sender_ip;
    MacAddr  target_mac;
    IPv4Addr target_ip;
} __attribute__((packed));
static_assert(sizeof(Packet) == 28);

enum class State : u8 {
    Free,     // slot unused
    Pending,  // request sent, awaiting reply
    Resolved, // mac known
};

struct Entry {
    IPv4Addr   ip           = {};
    MacAddr    mac          = {};
    State      state        = State::Free;
    u32        retries      = 0;
    u64        deadline_ms  = 0;  // resolved: expiry; pending: next re-request
    u64        last_used_ms = 0;  // for lru reuse
    AutoPacket pending      = {}; // one packet held until resolution
};

// handle a received arp packet (eth header already consumed); replies to
// requests for our ip and learns sender mappings, flushing pending packets
auto input(Stack& stack, AutoPacket packet) -> coop::Async<void>;

// broadcast a who-has for target_ip (uses stack.addr as the sender, 0.0.0.0
// before one is configured). the reply is learned by input() into the table
auto request(Stack& stack, IPv4Addr target_ip) -> coop::Async<bool>;

// resolve next_hop and send the ipv4 packet; holds it and requests the mac if
// not yet known (one packet held per entry, replacing any prior)
auto resolve_and_send(Stack& stack, IPv4Addr next_hop, AutoPacket packet) -> coop::Async<bool>;

// learn a mapping (e.g. from an inbound ipv4 frame's ethernet source)
auto cache(Stack& stack, IPv4Addr ip, MacAddrRef mac) -> coop::Async<void>;

// re-request pending entries and age out resolved ones
auto tick(Stack& stack) -> coop::Async<void>;
} // namespace net::arp
