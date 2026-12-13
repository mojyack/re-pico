// protocol tests: checksum, arp reply/resolve, icmp echo, ping flow, udp rx/tx,
// dhcp lease acquisition, tcp. the datapath is coroutine-based, so
// each test is an Async driven to completion on a throwaway Runner; a capturing
// NetIf collects every tx frame so the test can inspect the wire.
#include <stdio.h>

#include <coop/promise.hpp>
#include <coop/runner.hpp>
#include <coop/task-handle.hpp>
#include <coop/timer.hpp>
#include <net/arp.hpp>
#include <net/dhcp.hpp>
#include <net/ethernet.hpp>
#include <net/icmp.hpp>
#include <net/ip.hpp>
#include <net/stack.hpp>
#include <net/tcp.hpp>
#include <net/udp.hpp>

#include <noxx/assert.hpp>
#include <noxx/buf-reader.hpp>
#include <noxx/endian.hpp>
#include <noxx/malloc.hpp>

namespace {
constexpr auto bcast    = net::MacAddr{0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
constexpr auto our_mac  = net::MacAddr{0x02, 0x00, 0x00, 0x00, 0x00, 0x01};
constexpr auto peer_mac = net::MacAddr{0x02, 0x00, 0x00, 0x00, 0x00, 0x02};
constexpr auto our_ip   = net::IPv4Addr{192, 168, 7, 2};
constexpr auto peer_ip  = net::IPv4Addr{192, 168, 7, 1};

// captured tx frames, fifo
auto cap      = noxx::Array<net::Packet*, 16>();
auto cap_head = usize(0);
auto cap_tail = usize(0);

// a NetIf that captures every tx frame instead of putting it on a wire
struct CapNetIf : net::NetIf {
    auto is_up() const -> bool override {
        return true;
    }
    auto get_mac_addr() const -> net::MacAddrRef override {
        return our_mac;
    }
    auto tx(net::AutoPacket packet) -> coop::Async<bool> override {
        cap[cap_tail++ % 16] = packet.release();
        co_return true;
    }
};

auto cap_pop() -> net::AutoPacket {
    if(cap_head == cap_tail) {
        return net::AutoPacket(nullptr);
    }
    return net::AutoPacket(cap[cap_head++ % 16]);
}

auto cap_count() -> usize {
    return cap_tail - cap_head;
}

// drive a test coroutine to completion on a fresh runner; returns its result
auto run_sync(coop::Async<bool> task) -> bool {
    auto runner = coop::Runner();
    auto ok     = false;
    if(!runner.push_task([](coop::Async<bool> task, bool& ok) -> coop::Async<void> {
           ok = co_await noxx::move(task);
       }(noxx::move(task), ok))) {
        return false;
    }
    runner.run();
    return ok;
}

// deliver a raw ethernet frame and run it through the stack
auto inject(net::NetIf& netif, const noxx::Span<const u8> bytes) -> coop::Async<void> {
    auto packet  = net::AutoPacket(net::packet_alloc());
    packet->head = 0;
    packet->len  = u16(bytes.size());
    noxx::memcpy(packet->buf, bytes.data, bytes.size());
    co_await netif.rx(noxx::move(packet));
}

auto make_stack(CapNetIf& netif, net::Stack& stack) -> void {
    netif         = CapNetIf();
    stack         = net::Stack();
    stack.addr    = our_ip;
    stack.netmask = {255, 255, 255, 0};
    stack.gateway = {192, 168, 7, 254};
    stack.init(netif);
}

auto put_eth(u8* const p, const net::MacAddr dst, const net::MacAddr src, const u16 type) -> void {
    auto& eth = *(net::EthernetHeader*)p;
    noxx::memcpy(eth.dst.data, dst.data, 6);
    noxx::memcpy(eth.src.data, src.data, 6);
    eth.ethertype = noxx::byteswap(type);
}

// write the ipv4 header in front of an l4 segment of l4_len bytes at
// out + 14 + 20; returns the total frame length
auto put_ipv4(u8* const out, const u8 proto, const net::IPv4Addr src, const net::IPv4Addr dst, const usize l4_len) -> usize {
    auto& ip       = *(net::ipv4::Header*)(out + 14);
    ip             = net::ipv4::Header{};
    ip.version_ihl = 0x45;
    ip.total_len   = noxx::byteswap(u16(sizeof(net::ipv4::Header) + l4_len));
    ip.ttl         = 64;
    ip.proto       = proto;
    ip.src         = src;
    ip.dst         = dst;
    ip.checksum    = noxx::byteswap(net::ipv4::checksum({(const u8*)&ip, sizeof(ip)}));
    return 14 + sizeof(net::ipv4::Header) + l4_len;
}

auto build_arp(const u16 op, const net::MacAddr sender_mac, const net::IPv4Addr sender_ip, const net::MacAddr target_mac, const net::IPv4Addr target_ip) -> net::arp::Packet {
    return net::arp::Packet{
        .hw_type    = noxx::byteswap(u16(1)),
        .proto_type = noxx::byteswap(u16(net::EtherType::IPv4)),
        .hw_len     = 6,
        .proto_len  = 4,
        .op         = noxx::byteswap(op),
        .sender_mac = sender_mac,
        .sender_ip  = sender_ip,
        .target_mac = target_mac,
        .target_ip  = target_ip,
    };
}

// the resolved arp entry for ip, null if unknown or pending
auto arp_resolved(net::Stack& stack, const net::IPv4Addr ip) -> const net::arp::Entry* {
    for(const auto& entry : stack.arp_entries.data) {
        if(entry.state == net::arp::State::Resolved && entry.ip == ip) {
            return &entry;
        }
    }
    return nullptr;
}

auto test_checksum() -> bool {
    constexpr auto error_value = false;

    // a header with a valid checksum must sum to zero over its full extent
    auto header        = net::ipv4::Header{};
    header.version_ihl = 0x45;
    header.total_len   = noxx::byteswap(u16(60));
    header.ttl         = 64;
    header.proto       = net::ipv4::Proto::Icmp;
    header.src         = our_ip;
    header.dst         = peer_ip;
    header.checksum    = 0;
    header.checksum    = noxx::byteswap(net::ipv4::checksum({(const u8*)&header, sizeof(header)}));
    ensure(net::ipv4::checksum({(const u8*)&header, sizeof(header)}) == 0);
    return true;
}

auto test_arp_reply() -> coop::Async<bool> {
    constexpr auto error_value = false;

    auto netif = CapNetIf();
    auto stack = net::Stack();
    make_stack(netif, stack);
    cap_head = cap_tail = 0;

    // who-has our_ip, tell peer_ip
    auto frame = noxx::Array<u8, 42>();
    put_eth(frame.data, {0xff, 0xff, 0xff, 0xff, 0xff, 0xff}, peer_mac, net::EtherType::Arp);
    const auto body = build_arp(net::arp::Op::Request, peer_mac, peer_ip, {}, our_ip);
    noxx::memcpy(frame.data + 14, &body, sizeof(body));
    co_await inject(netif, frame);

    // exactly one reply frame
    co_ensure(cap_count() == 1);
    auto reply = cap_pop();
    co_ensure(reply->len == 42);
    const auto& eth = *(const net::EthernetHeader*)reply->data();
    co_ensure(noxx::byteswap(eth.ethertype) == net::EtherType::Arp);
    co_ensure(eth.dst == peer_mac);
    co_ensure(eth.src == our_mac);
    const auto& ap = *(const net::arp::Packet*)(reply->data() + 14);
    co_ensure(noxx::byteswap(ap.op) == net::arp::Op::Reply);
    co_ensure(ap.sender_ip == our_ip);
    co_ensure(ap.sender_mac == our_mac);
    co_ensure(ap.target_ip == peer_ip);

    // and the sender got learned
    const auto entry = arp_resolved(stack, peer_ip);
    co_ensure(entry != nullptr && entry->mac == peer_mac);
    co_return true;
}

// build an ethernet+ipv4+icmp echo frame into out; returns total length
auto build_echo(u8* const out, const net::MacAddr src_mac, const net::IPv4Addr src_ip, const net::IPv4Addr dst_ip, const u8 icmp_type, const u16 id, const u16 seq, const usize payload_len) -> usize {
    put_eth(out, our_mac, src_mac, net::EtherType::IPv4);

    const auto icmp_len = sizeof(net::icmp::EchoHeader) + payload_len;
    auto&      icmp     = *(net::icmp::EchoHeader*)(out + 14 + sizeof(net::ipv4::Header));
    icmp.type           = icmp_type;
    icmp.code           = 0;
    icmp.checksum       = 0;
    icmp.id             = noxx::byteswap(id);
    icmp.seq            = noxx::byteswap(seq);
    for(auto i = usize(0); i < payload_len; i += 1) {
        ((u8*)&icmp)[sizeof(net::icmp::EchoHeader) + i] = u8(0xa0 + i);
    }
    icmp.checksum = noxx::byteswap(net::ipv4::checksum({(const u8*)&icmp, icmp_len}));

    return put_ipv4(out, net::ipv4::Proto::Icmp, src_ip, dst_ip, icmp_len);
}

auto test_icmp_echo_reply() -> coop::Async<bool> {
    constexpr auto error_value = false;

    auto netif = CapNetIf();
    auto stack = net::Stack();
    make_stack(netif, stack);
    cap_head = cap_tail = 0;

    // learn the peer first so the reply goes out without an arp round trip
    co_await net::arp::cache(stack, peer_ip, peer_mac);

    auto       frame = noxx::Array<u8, 128>();
    const auto n     = build_echo(frame.data, peer_mac, peer_ip, our_ip, net::icmp::Type::EchoRequest, 0x1234, 7, 16);
    co_await inject(netif, {frame.data, n});

    co_ensure(cap_count() == 1);
    auto        reply = cap_pop();
    const auto& eth   = *(const net::EthernetHeader*)reply->data();
    co_ensure(noxx::byteswap(eth.ethertype) == net::EtherType::IPv4);
    co_ensure(eth.dst == peer_mac);
    const auto& ip = *(const net::ipv4::Header*)(reply->data() + 14);
    co_ensure(ip.proto == net::ipv4::Proto::Icmp);
    co_ensure(ip.src == our_ip);
    co_ensure(ip.dst == peer_ip);
    co_ensure(net::ipv4::checksum({(const u8*)&ip, sizeof(ip)}) == 0); // valid ip checksum
    const auto  icmp_len = usize(noxx::byteswap(ip.total_len)) - sizeof(ip);
    const auto& icmp     = *(const net::icmp::EchoHeader*)(reply->data() + 14 + sizeof(ip));
    co_ensure(icmp.type == net::icmp::Type::EchoReply);
    co_ensure(noxx::byteswap(icmp.id) == 0x1234);
    co_ensure(noxx::byteswap(icmp.seq) == 7);
    co_ensure(net::ipv4::checksum({(const u8*)&icmp, icmp_len}) == 0); // valid icmp checksum
    co_return true;
}

auto reply_id  = u16(0);
auto reply_seq = u16(0);
auto reply_len = usize(0);

auto on_echo_reply(net::Stack& /*self*/, const net::IPv4Addr /*src*/, const u16 id, const u16 seq, const noxx::Span<const u8> data) -> void {
    reply_id  = id;
    reply_seq = seq;
    reply_len = data.size();
}

auto test_ping_flow() -> coop::Async<bool> {
    constexpr auto error_value = false;

    auto netif = CapNetIf();
    auto stack = net::Stack();
    make_stack(netif, stack);
    stack.on_icmp_echo_reply = on_echo_reply;
    cap_head = cap_tail = 0;

    // outbound ping to an unresolved on-link host: only an arp request goes out
    co_ensure(co_await net::icmp::send_echo(stack, peer_ip, 0x2222, 1, 32));
    co_ensure(cap_count() == 1);
    auto        req = cap_pop();
    const auto& eth = *(const net::EthernetHeader*)req->data();
    co_ensure(noxx::byteswap(eth.ethertype) == net::EtherType::Arp);
    co_ensure(eth.dst == bcast);

    // arp reply flushes the pending echo request
    auto af = noxx::Array<u8, 42>();
    put_eth(af.data, our_mac, peer_mac, net::EtherType::Arp);
    const auto ab = build_arp(net::arp::Op::Reply, peer_mac, peer_ip, our_mac, our_ip);
    noxx::memcpy(af.data + 14, &ab, sizeof(ab));
    co_await inject(netif, af);

    co_ensure(cap_count() == 1);
    auto        echo = cap_pop();
    const auto& eeth = *(const net::EthernetHeader*)echo->data();
    co_ensure(noxx::byteswap(eeth.ethertype) == net::EtherType::IPv4);
    co_ensure(eeth.dst == peer_mac);
    const auto& ip = *(const net::ipv4::Header*)(echo->data() + 14);
    co_ensure(ip.proto == net::ipv4::Proto::Icmp);
    co_ensure(ip.dst == peer_ip);

    // feed the matching echo reply back; the callback must fire
    reply_id = reply_seq = 0;
    reply_len            = 0;
    auto       rf        = noxx::Array<u8, 128>();
    const auto n         = build_echo(rf.data, peer_mac, peer_ip, our_ip, net::icmp::Type::EchoReply, 0x2222, 1, 32);
    co_await inject(netif, {rf.data, n});
    co_ensure(reply_id == 0x2222);
    co_ensure(reply_seq == 1);
    co_ensure(reply_len == 32);
    co_return true;
}

auto test_arp_retry() -> coop::Async<bool> {
    constexpr auto error_value = false;

    auto netif = CapNetIf();
    auto stack = net::Stack();
    make_stack(netif, stack);
    cap_head = cap_tail = 0;

    // unresolved send queues one request
    co_ensure(co_await net::icmp::send_echo(stack, peer_ip, 1, 1, 0));
    co_ensure(cap_count() == 1);
    (void)cap_pop();

    // ticking past each retry interval re-requests, up to max_retries total
    auto now = u64(0);
    for(auto i = usize(0); i < net::arp::max_retries; i += 1) {
        now += net::arp::retry_interval_ms;
        co_await stack.tick(now);
    }
    // (max_retries - 1) additional requests after the first
    co_ensure(cap_count() == net::arp::max_retries - 1);
    while(cap_pop().get() != nullptr) {
    }

    // one more tick gives up and drops the entry
    now += net::arp::retry_interval_ms;
    co_await stack.tick(now);
    co_ensure(arp_resolved(stack, peer_ip) == nullptr);
    co_return true;
}
// build an ethernet+ipv4+udp frame into out; returns total length. a zero udp
// checksum marks "not computed" on the wire, so compute the real one
auto build_udp(u8* const out, const net::MacAddr src_mac, const net::IPv4Addr src_ip, const net::IPv4Addr dst_ip, const u16 src_port, const u16 dst_port, const noxx::Span<const u8> payload) -> usize {
    put_eth(out, our_mac, src_mac, net::EtherType::IPv4);

    const auto udp_len = sizeof(net::udp::Header) + payload.size();
    auto&      udp     = *(net::udp::Header*)(out + 14 + sizeof(net::ipv4::Header));
    udp.src_port       = noxx::byteswap(src_port);
    udp.dst_port       = noxx::byteswap(dst_port);
    udp.len            = noxx::byteswap(u16(udp_len));
    udp.checksum       = 0;
    noxx::memcpy((u8*)&udp + sizeof(udp), payload.data, payload.size());
    udp.checksum = noxx::byteswap(net::ipv4::l4_checksum(src_ip, dst_ip, net::ipv4::Proto::Udp, {(const u8*)&udp, udp_len}));

    return put_ipv4(out, net::ipv4::Proto::Udp, src_ip, dst_ip, udp_len);
}

auto udp_rx_src      = net::IPv4Addr();
auto udp_rx_src_port = u16(0);
auto udp_rx_data     = noxx::Array<u8, 64>();
auto udp_rx_len      = usize(0);

auto on_udp_rx(net::Stack& /*stack*/, net::udp::Socket& /*self*/, const net::IPv4Addr src, const u16 src_port, const noxx::Span<const u8> data) -> void {
    udp_rx_src      = src;
    udp_rx_src_port = src_port;
    udp_rx_len      = data.size();
    noxx::memcpy(udp_rx_data.data, data.data, data.size());
}

auto test_udp() -> coop::Async<bool> {
    constexpr auto error_value = false;

    auto netif = CapNetIf();
    auto stack = net::Stack();
    make_stack(netif, stack);
    cap_head = cap_tail = 0;

    auto socket  = net::udp::Socket();
    socket.port  = 7;
    socket.on_rx = on_udp_rx;
    co_ensure(net::udp::bind(stack, socket));
    auto dup = net::udp::Socket();
    dup.port = 7;
    co_ensure(!net::udp::bind(stack, dup), "duplicate bind must fail");

    // inbound datagram reaches the socket hook
    constexpr auto payload = noxx::to_array<u8>({'h', 'e', 'l', 'l', 'o'});
    auto           frame   = noxx::Array<u8, 128>();
    const auto     n       = build_udp(frame.data, peer_mac, peer_ip, our_ip, 12345, 7, payload);
    udp_rx_len             = 0;
    co_await inject(netif, {frame.data, n});
    co_ensure(udp_rx_src == peer_ip);
    co_ensure(udp_rx_src_port == 12345);
    co_ensure(udp_rx_len == payload.size());
    co_ensure(noxx::memcmp(udp_rx_data.data, payload.data, payload.size()) == 0);

    // a corrupt udp checksum is dropped (the ip header checksum is unaffected)
    frame[14 + sizeof(net::ipv4::Header) + 6] ^= 0xff;
    udp_rx_len = 0;
    co_await inject(netif, {frame.data, n});
    co_ensure(udp_rx_len == 0, "corrupt datagram must not be delivered");

    // outbound send emits a well-formed datagram
    co_await net::arp::cache(stack, peer_ip, peer_mac);
    const auto headroom = sizeof(net::EthernetHeader) + sizeof(net::ipv4::Header) + sizeof(net::udp::Header);
    auto       out      = net::AutoPacket(net::packet_alloc(headroom));
    co_ensure(out.get() != nullptr);
    const auto body = out->append(payload.size());
    co_ensure(body != nullptr);
    noxx::memcpy(body, payload.data, payload.size());
    co_ensure(co_await net::udp::send(stack, peer_ip, 7, 12345, noxx::move(out)));
    co_ensure(cap_count() == 1);
    auto        sent = cap_pop();
    const auto& ip   = *(const net::ipv4::Header*)(sent->data() + 14);
    co_ensure(ip.proto == net::ipv4::Proto::Udp);
    co_ensure(ip.dst == peer_ip);
    const auto& udp = *(const net::udp::Header*)(sent->data() + 14 + sizeof(ip));
    co_ensure(noxx::byteswap(udp.src_port) == 7);
    co_ensure(noxx::byteswap(udp.dst_port) == 12345);
    const auto udp_len = usize(noxx::byteswap(udp.len));
    co_ensure(udp_len == sizeof(udp) + payload.size());
    co_ensure(net::ipv4::l4_checksum(ip.src, ip.dst, net::ipv4::Proto::Udp, {(const u8*)&udp, udp_len}) == 0); // valid udp checksum
    co_ensure(noxx::memcmp((const u8*)&udp + sizeof(udp), payload.data, payload.size()) == 0);

    net::udp::unbind(stack, socket);
    co_return true;
}

// dhcp wire helpers

constexpr auto server_ip  = peer_ip;
constexpr auto offered_ip = net::IPv4Addr{192, 168, 7, 50};

// find a dhcp option body in an options block
auto find_option(const noxx::Span<const u8> options, const u8 code) -> noxx::Optional<noxx::Span<const u8>> {
    constexpr auto error_value = noxx::nullopt;

    auto reader = noxx::SpanReader(options);
    while(true) {
        unwrap(c, reader.read(1));
        if(c == net::dhcp::Option::Pad) {
            continue;
        }
        if(c == net::dhcp::Option::End) {
            break;
        }
        unwrap(len, reader.read(1));
        unwrap(body, reader.read_span(len));
        if(c == code) {
            return noxx::Span<const u8>(body);
        }
    }
    return noxx::nullopt;
}

// build an ethernet+ipv4+udp+dhcp server reply into out; returns total length
auto build_dhcp_reply(u8* const out, const u8 msg_type, const u32 xid, const net::IPv4Addr ip_dst) -> usize {
    auto  dhcp    = noxx::Array<u8, sizeof(net::dhcp::Header) + 32>();
    auto& header  = *(net::dhcp::Header*)dhcp.data;
    header        = net::dhcp::Header{};
    header.op     = net::dhcp::Op::BootReply;
    header.htype  = net::dhcp::HType::Ethernet;
    header.hlen   = net::MacAddr::size();
    header.xid    = noxx::byteswap(xid);
    header.yiaddr = offered_ip;
    header.cookie = noxx::byteswap(net::dhcp::magic_cookie);
    noxx::memcpy(header.chaddr, our_mac.data, net::MacAddr::size());
    auto p = dhcp.data + sizeof(header);
    *p++   = net::dhcp::Option::MessageType;
    *p++   = 1;
    *p++   = msg_type;
    *p++   = net::dhcp::Option::ServerId;
    *p++   = 4;
    noxx::memcpy(p, server_ip.data, 4), p += 4;
    *p++ = net::dhcp::Option::SubnetMask;
    *p++ = 4;
    *p++ = 255, *p++ = 255, *p++ = 255, *p++ = 0;
    *p++ = net::dhcp::Option::Router;
    *p++ = 4;
    noxx::memcpy(p, server_ip.data, 4), p += 4;
    *p++ = net::dhcp::Option::LeaseTime;
    *p++ = 4;
    *p++ = 0, *p++ = 0, *p++ = 0x0e, *p++ = 0x10; // 3600 s
    *p++ = net::dhcp::Option::End;
    return build_udp(out, peer_mac, server_ip, ip_dst, net::dhcp::server_port, net::dhcp::client_port, {dhcp.data, usize(p - dhcp.data)});
}

// pop one captured frame and validate the dhcp client message layers; returns
// the dhcp payload span within the passed packet
auto check_dhcp_tx(net::AutoPacket& packet, const u8 want_type) -> noxx::Optional<noxx::Span<const u8>> {
    constexpr auto error_value = noxx::nullopt;

    packet = cap_pop();
    ensure(packet.get() != nullptr);
    const auto& eth = *(const net::EthernetHeader*)packet->data();
    ensure(eth.dst == bcast);
    ensure(noxx::byteswap(eth.ethertype) == net::EtherType::IPv4);
    const auto& ip = *(const net::ipv4::Header*)(packet->data() + 14);
    ensure(ip.proto == net::ipv4::Proto::Udp);
    ensure(ip.src == net::ipv4_any);
    ensure(ip.dst == net::ipv4_broadcast);
    const auto& udp = *(const net::udp::Header*)(packet->data() + 14 + sizeof(ip));
    ensure(noxx::byteswap(udp.src_port) == net::dhcp::client_port);
    ensure(noxx::byteswap(udp.dst_port) == net::dhcp::server_port);
    const auto udp_len = usize(noxx::byteswap(udp.len));
    ensure(net::ipv4::l4_checksum(ip.src, ip.dst, net::ipv4::Proto::Udp, {(const u8*)&udp, udp_len}) == 0);
    const auto& dhcp = *(const net::dhcp::Header*)((const u8*)&udp + sizeof(udp));
    ensure(dhcp.op == net::dhcp::Op::BootRequest);
    ensure(noxx::memcmp(dhcp.chaddr, our_mac.data, 6) == 0);
    ensure(noxx::byteswap(dhcp.cookie) == net::dhcp::magic_cookie);
    auto options = noxx::Span<const u8>{(const u8*)&dhcp + sizeof(dhcp), udp_len - sizeof(udp) - sizeof(dhcp)};
    unwrap(type, find_option(options, net::dhcp::Option::MessageType));
    ensure(type.size() == 1 && type[0] == want_type);
    return noxx::move(options);
}

auto test_dhcp() -> coop::Async<bool> {
    constexpr auto error_value = false;

    auto netif = CapNetIf();
    auto stack = net::Stack();
    make_stack(netif, stack);
    stack.addr = stack.netmask = stack.gateway = {}; // unconfigured, dhcp fills these
    cap_head = cap_tail = 0;

    auto  client = net::dhcp::Client();
    auto  handle = coop::TaskHandle();
    auto& runner = *co_await coop::reveal_runner();
    co_ensure(runner.push_task(client.task(stack), &handle));
    co_await coop::sleep_ms(1); // let the discover go out

    // discover on the wire
    co_ensure(cap_count() == 1);
    auto packet = net::AutoPacket();
    co_ensure(check_dhcp_tx(packet, net::dhcp::MessageType::Discover));
    const auto& dhcp = *(const net::dhcp::Header*)(packet->data() + 14 + sizeof(net::ipv4::Header) + sizeof(net::udp::Header));
    const auto  xid  = noxx::byteswap(dhcp.xid);

    // offer (broadcast) elicits a request carrying the offered ip + server id
    auto       frame = noxx::Array<u8, 512>();
    const auto on    = build_dhcp_reply(frame.data, net::dhcp::MessageType::Offer, xid, net::ipv4_broadcast);
    co_await inject(netif, {frame.data, on});
    co_await coop::sleep_ms(1);
    co_ensure(cap_count() == 1);
    co_unwrap(options, check_dhcp_tx(packet, net::dhcp::MessageType::Request));
    co_unwrap(req_ip, find_option(options, net::dhcp::Option::RequestedIp));
    auto addr_span = noxx::Span<const u8>(offered_ip);
    co_ensure(req_ip == addr_span);
    co_unwrap(srv_id, find_option(options, net::dhcp::Option::ServerId));
    addr_span = noxx::Span<const u8>(server_ip);
    co_ensure(srv_id == addr_span);

    // ack (unicast to the offered address, accepted while unconfigured) binds
    const auto an = build_dhcp_reply(frame.data, net::dhcp::MessageType::Ack, xid, offered_ip);
    co_await inject(netif, {frame.data, an});
    co_await coop::sleep_ms(1);
    co_ensure(client.state == net::dhcp::State::Bound);
    co_ensure(stack.addr == offered_ip);
    const auto want_mask = net::IPv4Addr{255, 255, 255, 0};
    co_ensure(stack.netmask == want_mask);
    co_ensure(stack.gateway == server_ip);
    co_ensure(client.lease.lease_s == 3600);

    handle.cancel();
    co_return true;
}

// tcp wire helpers

// build an ethernet+ipv4+tcp frame into out; returns total length
auto build_tcp(u8* const out, const u16 src_port, const u16 dst_port, const u32 seq, const u32 ack, const u8 flags, const noxx::Span<const u8> payload, const u16 wnd = 4096) -> usize {
    put_eth(out, our_mac, peer_mac, net::EtherType::IPv4);

    const auto tcp_len = sizeof(net::tcp::Header) + payload.size();
    auto&      tcp     = *(net::tcp::Header*)(out + 14 + sizeof(net::ipv4::Header));
    tcp                = net::tcp::Header{};
    tcp.src_port       = noxx::byteswap(src_port);
    tcp.dst_port       = noxx::byteswap(dst_port);
    tcp.seq            = noxx::byteswap(seq);
    tcp.ack            = noxx::byteswap(ack);
    tcp.data_off       = u8(sizeof(net::tcp::Header) / 4 << 4);
    tcp.flags          = flags;
    tcp.window         = noxx::byteswap(wnd);
    noxx::memcpy((u8*)&tcp + sizeof(tcp), payload.data, payload.size());
    tcp.checksum = noxx::byteswap(net::ipv4::l4_checksum(peer_ip, our_ip, net::ipv4::Proto::Tcp, {(const u8*)&tcp, tcp_len}));

    return put_ipv4(out, net::ipv4::Proto::Tcp, peer_ip, our_ip, tcp_len);
}

// pop one captured frame and validate the ip/tcp layers; returns the tcp
// header (payload follows per data_off) within the passed packet
auto check_tcp_tx(net::AutoPacket& packet) -> const net::tcp::Header* {
    constexpr auto error_value = nullptr;

    packet = cap_pop();
    ensure(packet.get() != nullptr);
    const auto& eth = *(const net::EthernetHeader*)packet->data();
    ensure(noxx::byteswap(eth.ethertype) == net::EtherType::IPv4);
    const auto& ip = *(const net::ipv4::Header*)(packet->data() + 14);
    ensure(ip.proto == net::ipv4::Proto::Tcp);
    ensure(ip.dst == peer_ip);
    const auto tcp_len = usize(noxx::byteswap(ip.total_len)) - sizeof(ip);
    const auto tcp     = (const net::tcp::Header*)(packet->data() + 14 + sizeof(ip));
    ensure(net::ipv4::l4_checksum(ip.src, ip.dst, net::ipv4::Proto::Tcp, {(const u8*)tcp, tcp_len}) == 0);
    return tcp;
}

auto tcp_payload(const net::AutoPacket& packet) -> noxx::Span<const u8> {
    const auto& ip      = *(const net::ipv4::Header*)(packet->data() + 14);
    const auto  tcp_len = usize(noxx::byteswap(ip.total_len)) - sizeof(ip);
    const auto  tcp     = (const u8*)(packet->data() + 14 + sizeof(ip));
    const auto  off     = usize(tcp[12] >> 4) * 4;
    return {tcp + off, tcp_len - off};
}

constexpr auto peer_iss = u32(1000);

// drive the client handshake against a scripted peer on port 80; returns the
// established connection's iss via out
auto tcp_handshake(net::NetIf& netif, net::Stack& stack, net::tcp::Conn& conn, u32& iss) -> coop::Async<bool> {
    constexpr auto error_value = false;

    auto  ok     = false;
    auto  handle = coop::TaskHandle();
    auto& runner = *co_await coop::reveal_runner();
    co_ensure(runner.push_task([](net::tcp::Conn& conn, net::Stack& stack, bool& ok) -> coop::Async<void> {
        ok = co_await conn.connect(stack, peer_ip, 80);
    }(conn, stack, ok),
                               &handle));
    co_await coop::sleep_ms(1);

    // a syn with our mss option goes out
    co_ensure(cap_count() == 1);
    auto        packet = net::AutoPacket();
    const auto* syn    = check_tcp_tx(packet);
    co_ensure(syn != nullptr);
    co_ensure(syn->flags == net::tcp::Flags::Syn);
    co_ensure(noxx::byteswap(syn->dst_port) == 80);
    co_ensure((syn->data_off >> 4) == 6, "mss option expected");
    iss                   = noxx::byteswap(syn->seq);
    const auto local_port = noxx::byteswap(syn->src_port);

    // syn-ack completes the handshake and elicits an ack
    auto       frame = noxx::Array<u8, 128>();
    const auto n     = build_tcp(frame.data, 80, local_port, peer_iss, iss + 1, net::tcp::Flags::Syn | net::tcp::Flags::Ack, {});
    co_await inject(netif, {frame.data, n});
    co_await coop::sleep_ms(1);
    co_ensure(ok, "connect did not resolve");
    co_ensure(conn.state == net::tcp::State::Established);
    co_ensure(cap_count() == 1);
    const auto* ack = check_tcp_tx(packet);
    co_ensure(ack != nullptr);
    co_ensure(ack->flags == net::tcp::Flags::Ack);
    co_ensure(noxx::byteswap(ack->seq) == iss + 1);
    co_ensure(noxx::byteswap(ack->ack) == peer_iss + 1);
    co_return true;
}

auto test_tcp_client() -> coop::Async<bool> {
    constexpr auto error_value = false;

    auto netif = CapNetIf();
    auto stack = net::Stack();
    make_stack(netif, stack);
    co_await net::arp::cache(stack, peer_ip, peer_mac);
    cap_head = cap_tail = 0;

    auto conn = net::tcp::Conn();
    auto iss  = u32(0);
    co_ensure(co_await tcp_handshake(netif, stack, conn, iss));
    const auto local_port = conn.local_port;

    // peer data lands in the ring, gets acked, and recv returns it
    constexpr auto hello = noxx::to_array<u8>({'h', 'e', 'l', 'l', 'o'});
    auto           frame = noxx::Array<u8, 128>();
    auto           n     = build_tcp(frame.data, 80, local_port, peer_iss + 1, iss + 1, net::tcp::Flags::Ack | net::tcp::Flags::Psh, hello);
    co_await inject(netif, {frame.data, n});
    co_ensure(cap_count() == 1);
    auto        packet = net::AutoPacket();
    const auto* ack    = check_tcp_tx(packet);
    co_ensure(ack != nullptr);
    co_ensure(noxx::byteswap(ack->ack) == peer_iss + 1 + hello.size());
    auto buf = noxx::Array<u8, 64>();
    co_unwrap(got, co_await conn.recv(stack, buf));
    co_ensure(got == hello.size());
    co_ensure(noxx::memcmp(buf.data, hello.data, hello.size()) == 0);

    // a duplicate of the same segment is re-acked but not re-delivered
    co_await inject(netif, {frame.data, n});
    co_ensure(cap_count() == 1);
    (void)cap_pop();
    co_ensure(conn.rx_len == 0);

    // our data goes out and send resolves on the ack
    auto  sent   = false;
    auto  handle = coop::TaskHandle();
    auto& runner = *co_await coop::reveal_runner();
    co_ensure(runner.push_task([](net::tcp::Conn& conn, net::Stack& stack, bool& sent) -> coop::Async<void> {
        constexpr auto world = noxx::to_array<u8>({'w', 'o', 'r', 'l', 'd'});
        sent                 = co_await conn.send(stack, world);
    }(conn, stack, sent),
                               &handle));
    co_await coop::sleep_ms(1);
    co_ensure(cap_count() == 1);
    const auto* seg = check_tcp_tx(packet);
    co_ensure(seg != nullptr);
    co_ensure((seg->flags & net::tcp::Flags::Psh) != 0);
    co_ensure(noxx::byteswap(seg->seq) == iss + 1);
    const auto body = tcp_payload(packet);
    co_ensure(body.size() == 5);
    co_ensure(noxx::memcmp(body.data, "world", 5) == 0);
    n = build_tcp(frame.data, 80, local_port, peer_iss + 1 + hello.size(), iss + 6, net::tcp::Flags::Ack, {});
    co_await inject(netif, {frame.data, n});
    co_await coop::sleep_ms(1);
    co_ensure(sent, "send did not resolve");

    // close: fin out, peer acks then closes; we end in time-wait
    auto closed = false;
    co_ensure(runner.push_task([](net::tcp::Conn& conn, net::Stack& stack, bool& closed) -> coop::Async<void> {
        co_await conn.close(stack);
        closed = true;
    }(conn, stack, closed),
                               &handle));
    co_await coop::sleep_ms(1);
    co_ensure(cap_count() == 1);
    const auto* fin = check_tcp_tx(packet);
    co_ensure(fin != nullptr);
    co_ensure((fin->flags & net::tcp::Flags::Fin) != 0);
    co_ensure(noxx::byteswap(fin->seq) == iss + 6);
    n = build_tcp(frame.data, 80, local_port, peer_iss + 6, iss + 7, net::tcp::Flags::Ack, {});
    co_await inject(netif, {frame.data, n});
    co_await coop::sleep_ms(1);
    co_ensure(conn.state == net::tcp::State::FinWait2);
    n = build_tcp(frame.data, 80, local_port, peer_iss + 6, iss + 7, net::tcp::Flags::Fin | net::tcp::Flags::Ack, {});
    co_await inject(netif, {frame.data, n});
    co_ensure(cap_count() == 1);
    (void)cap_pop(); // the ack of the peer's fin
    co_ensure(conn.state == net::tcp::State::TimeWait);
    co_await coop::sleep_ms(1);
    co_ensure(closed, "close did not resolve");

    // the time-wait linger expires via tick and frees the table slot
    co_await stack.tick(net::tcp::time_wait_ms + 1);
    co_ensure(conn.state == net::tcp::State::Closed);
    auto bound = false;
    for(const auto& slot : stack.tcp_conns.data) {
        bound = bound || slot == &conn;
    }
    co_ensure(!bound, "time-wait slot not reaped");
    co_return true;
}

auto test_tcp_listen() -> coop::Async<bool> {
    constexpr auto error_value = false;

    auto netif = CapNetIf();
    auto stack = net::Stack();
    make_stack(netif, stack);
    co_await net::arp::cache(stack, peer_ip, peer_mac);
    cap_head = cap_tail = 0;

    auto conn = net::tcp::Conn();
    co_ensure(conn.listen(stack, 7777));

    // syn elicits a syn-ack
    auto frame = noxx::Array<u8, 128>();
    auto n     = build_tcp(frame.data, 41000, 7777, peer_iss, 0, net::tcp::Flags::Syn, {});
    co_await inject(netif, {frame.data, n});
    co_ensure(conn.state == net::tcp::State::SynReceived);
    co_ensure(cap_count() == 1);
    auto        packet = net::AutoPacket();
    const auto* synack = check_tcp_tx(packet);
    co_ensure(synack != nullptr);
    co_ensure(synack->flags == (net::tcp::Flags::Syn | net::tcp::Flags::Ack));
    co_ensure(noxx::byteswap(synack->ack) == peer_iss + 1);
    const auto iss = noxx::byteswap(synack->seq);

    // the final ack establishes; data+fin then drains through recv
    n = build_tcp(frame.data, 41000, 7777, peer_iss + 1, iss + 1, net::tcp::Flags::Ack, {});
    co_await inject(netif, {frame.data, n});
    co_ensure(conn.state == net::tcp::State::Established);
    co_ensure(co_await conn.accept(stack));

    constexpr auto ping = noxx::to_array<u8>({'p', 'i', 'n', 'g'});
    n                   = build_tcp(frame.data, 41000, 7777, peer_iss + 1, iss + 1, net::tcp::Flags::Ack | net::tcp::Flags::Psh | net::tcp::Flags::Fin, ping);
    co_await inject(netif, {frame.data, n});
    co_ensure(conn.state == net::tcp::State::CloseWait);
    co_ensure(cap_count() == 1);
    (void)cap_pop();
    auto buf = noxx::Array<u8, 64>();
    co_unwrap(got, co_await conn.recv(stack, buf));
    co_ensure(got == ping.size());
    co_unwrap(eof, co_await conn.recv(stack, buf));
    co_ensure(eof == 0, "expected orderly eof");

    // close from close-wait: fin out, its ack fully closes
    auto  handle = coop::TaskHandle();
    auto& runner = *co_await coop::reveal_runner();
    co_ensure(runner.push_task(conn.close(stack), &handle));
    co_await coop::sleep_ms(1);
    co_ensure(conn.state == net::tcp::State::LastAck);
    co_ensure(cap_count() == 1);
    const auto* fin = check_tcp_tx(packet);
    co_ensure(fin != nullptr);
    co_ensure((fin->flags & net::tcp::Flags::Fin) != 0);
    n = build_tcp(frame.data, 41000, 7777, peer_iss + 5 + 1, iss + 2, net::tcp::Flags::Ack, {});
    co_await inject(netif, {frame.data, n});
    co_await coop::sleep_ms(1);
    co_ensure(conn.state == net::tcp::State::Closed);
    co_return true;
}

auto test_tcp_refused() -> coop::Async<bool> {
    constexpr auto error_value = false;

    auto netif = CapNetIf();
    auto stack = net::Stack();
    make_stack(netif, stack);
    co_await net::arp::cache(stack, peer_ip, peer_mac);
    cap_head = cap_tail = 0;

    auto  conn   = net::tcp::Conn();
    auto  done   = false;
    auto  ok     = true;
    auto  handle = coop::TaskHandle();
    auto& runner = *co_await coop::reveal_runner();
    co_ensure(runner.push_task([](net::tcp::Conn& conn, net::Stack& stack, bool& done, bool& ok) -> coop::Async<void> {
        ok   = co_await conn.connect(stack, peer_ip, 81);
        done = true;
    }(conn, stack, done, ok),
                               &handle));
    co_await coop::sleep_ms(1);
    co_ensure(cap_count() == 1);
    auto        packet = net::AutoPacket();
    const auto* syn    = check_tcp_tx(packet);
    co_ensure(syn != nullptr);
    const auto iss        = noxx::byteswap(syn->seq);
    const auto local_port = noxx::byteswap(syn->src_port);

    // rst+ack refuses the connection
    auto       frame = noxx::Array<u8, 128>();
    const auto n     = build_tcp(frame.data, 81, local_port, 0, iss + 1, net::tcp::Flags::Rst | net::tcp::Flags::Ack, {});
    co_await inject(netif, {frame.data, n});
    co_await coop::sleep_ms(1);
    co_ensure(done, "connect did not resolve");
    co_ensure(!ok, "refused connect must fail");
    co_ensure(conn.state == net::tcp::State::Closed);

    // a segment to a port nobody listens on elicits an rst
    const auto m = build_tcp(frame.data, 41000, 9999, 555, 0, net::tcp::Flags::Syn, {});
    co_await inject(netif, {frame.data, m});
    co_ensure(cap_count() == 1);
    const auto* rst = check_tcp_tx(packet);
    co_ensure(rst != nullptr);
    co_ensure((rst->flags & net::tcp::Flags::Rst) != 0);
    co_ensure(noxx::byteswap(rst->ack) == 556, "rst must ack the syn");
    co_return true;
}

auto test_tcp_retransmit() -> coop::Async<bool> {
    constexpr auto error_value = false;

    auto netif = CapNetIf();
    auto stack = net::Stack();
    make_stack(netif, stack);
    co_await net::arp::cache(stack, peer_ip, peer_mac);
    cap_head = cap_tail = 0;

    auto conn = net::tcp::Conn();
    auto iss  = u32(0);
    co_ensure(co_await tcp_handshake(netif, stack, conn, iss));

    // withhold the ack past the rto; the segment must be retransmitted
    auto  sent   = false;
    auto  handle = coop::TaskHandle();
    auto& runner = *co_await coop::reveal_runner();
    co_ensure(runner.push_task([](net::tcp::Conn& conn, net::Stack& stack, bool& sent) -> coop::Async<void> {
        constexpr auto data = noxx::to_array<u8>({'r', 'e', 't', 'x'});
        sent                = co_await conn.send(stack, data);
    }(conn, stack, sent),
                               &handle));
    co_await coop::sleep_ms(1);
    co_ensure(cap_count() == 1);
    (void)cap_pop();
    co_await coop::sleep_ms(net::tcp::rto_ms + 100);
    co_ensure(cap_count() == 1, "expected a retransmission");
    auto        packet = net::AutoPacket();
    const auto* seg    = check_tcp_tx(packet);
    co_ensure(seg != nullptr);
    co_ensure(noxx::byteswap(seg->seq) == iss + 1, "retransmission must restart at snd_una");
    const auto body = tcp_payload(packet);
    co_ensure(body.size() == 4);

    // the (late) ack lets send resolve
    auto       frame = noxx::Array<u8, 128>();
    const auto n     = build_tcp(frame.data, 80, conn.local_port, peer_iss + 1, iss + 5, net::tcp::Flags::Ack, {});
    co_await inject(netif, {frame.data, n});
    co_await coop::sleep_ms(1);
    co_ensure(sent, "send did not resolve after the ack");

    co_await conn.abort(stack);
    co_ensure(conn.state == net::tcp::State::Closed);
    (void)cap_pop(); // the rst
    co_return true;
}
} // namespace

auto main() -> int {
    constexpr auto error_value = 1;

    static auto heap = noxx::Array<u8, 1 << 20>(); // coop task/frame allocations
    noxx::set_heap(heap.data, heap.size());
    net::packet_pool_init();

    ensure(test_checksum());
    ensure(run_sync(test_arp_reply()));
    ensure(run_sync(test_icmp_echo_reply()));
    ensure(run_sync(test_ping_flow()));
    ensure(run_sync(test_arp_retry()));
    ensure(run_sync(test_udp()));
    ensure(run_sync(test_dhcp()));
    ensure(run_sync(test_tcp_client()));
    ensure(run_sync(test_tcp_listen()));
    ensure(run_sync(test_tcp_refused()));
    ensure(run_sync(test_tcp_retransmit()));
    printf("all tests passed\n");
    return 0;
}
