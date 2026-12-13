#include <cond-event.hpp>
#include <coop/ext-event.hpp>
#include <coop/promise.hpp>
#include <coop/timer.hpp>
#include <net/packet-buf.hpp>
#include <noxx/algorithm.hpp>
#include <noxx/array.hpp>
#include <noxx/defer.hpp>
#include <noxx/endian.hpp>
#include <noxx/format.hpp>
#include <print.hpp>

#include "command.hpp"
#include "dot11.hpp"
#include "halow.hpp"
#include "yaps.hpp"

#include <noxx/assert.hpp>

namespace halow {
namespace {
constexpr auto host_id_seq_mask = u16(0xfff0);

constexpr auto response_timeout_us = u64(600'000);

constexpr auto rx_error_limit      = u32(8); // consecutive rx stream errors treated as a desync
constexpr auto rx_error_backoff_ms = u64(5); // breather between rx errors, the irq line stays asserted

auto seq      = u16(0);
auto desynced = false; // rx stream wedged, chip reboot required

// the response send_command is waiting for, filled by rx_task
struct PendingResponse {
    u16            id;
    u16            host_id;
    noxx::Span<u8> resp;
    usize          copy_len = 0;
    u16            vif      = 0;
    i32            status   = 0;
    bool           done     = false;
};

auto pending_response = (PendingResponse*)nullptr;
auto response_event   = CondEvent<[] { return pending_response != nullptr && pending_response->done; }>();

// small ring of recent events, drained by pop_event
constexpr auto event_ring_size = u32(4);
auto           event_ring      = noxx::Array<Event, event_ring_size>();
auto           event_head      = u32(0);
auto           event_count     = u32(0);

// a command-channel frame: events land in the ring, the awaited response fills
// the pending slot, anything else is logged and dropped
auto handle_command_frame(const noxx::Span<const u8> frame) -> void {
    const auto& header = *(const CommandHeader*)frame.data;
    if(frame.size() < sizeof(CommandHeader) || sizeof(CommandHeader) + header.len > frame.size()) {
        return;
    }
    if(header.flags & CommandFlag::Event) {
        print<"halow: event 0x{04x} len {}\n">(header.message_id, header.len);
        if(event_count == event_ring_size) {
            print<"halow: event ring full, dropping event\n">();
            return;
        }
        event_ring[(event_head + event_count) % event_ring_size] = {
            .id  = header.message_id,
            .arg = header.len >= 1 ? frame[sizeof(CommandHeader)] : u8(0),
        };
        event_count += 1;
        return;
    }
    const auto p = pending_response;
    if(p == nullptr || !(header.flags & CommandFlag::Resp) || header.message_id != p->id ||
       (header.host_id & host_id_seq_mask) != p->host_id) {
        print<"halow: stray response 0x{04x}:0x{04x}\n">(header.message_id, header.host_id);
        return;
    }
    const auto& resp = *(const CommandResponse*)&header;
    if(header.len < sizeof(resp.status)) {
        print<"halow: malformed response 0x{04x}\n">(header.message_id);
        return;
    }
    p->status   = resp.status;
    p->vif      = header.vif_id;
    p->copy_len = noxx::min(header.len - sizeof(resp.status), p->resp.size());
    noxx::memcpy(p->resp.data, resp.data, p->copy_len);
    p->done = true;
    response_event.notify();
}

// one from-chip frame out of the yaps stream, demultiplexed
auto dispatch_rx(net::AutoPacket packet) -> void {
    auto&      hdr     = *(SkbHeader*)packet->data();
    const auto payload = skb_payload(*packet);
    switch(hdr.channel) {
    case SkbChan::Command:
        handle_command_frame(payload);
        return;
    case SkbChan::TxStatus:
        // tx status reports carry no payload for anyone to consume
        if(payload.size() >= sizeof(SkbHeader::TxStatus)) {
            const auto& status = *(const SkbHeader::TxStatus*)payload.data;
            print<"halow: tx status pkt {} {}\n">(status.pkt_id, (status.flags & TxFlag::NoAck) ? "no-ack" : "acked");
        }
        return;
    }
    // an air frame, its consumers see the 802.11 frame without the fcs
    if(hdr.rx_status.flags & RxFlag::FcsIncluded) {
        if(hdr.len < dot11::fcs_len) {
            return;
        }
        hdr.len -= dot11::fcs_len;
    }
    // s1g beacons stream in continuously once a channel is set and nobody
    // consumes them; drop them here so they cannot crowd the bounded rx
    // backlog and the packet pool out of useful frames
    if(hdr.len < sizeof(u16) || (noxx::load_le<u16>(payload.data) & dot11::Fc::VerTypeSubMask) == dot11::Fc::S1gBeacon) {
        return;
    }
    push_rx_backlog(packet.release());
}
} // namespace

auto send_command(const u16 id, const noxx::Span<const u8> req, const noxx::Span<u8> resp, const u16 vif, u16* const resp_vif) -> coop::Async<noxx::Optional<usize>> {
    constexpr auto error_value = noxx::nullopt;

    co_ensure(pending_response == nullptr, "command already in flight");
    seq                = seq % 0xfff + 1;
    const auto host_id = u16(seq << 4);

    // armed before the send; yaps_tx suspends, the response may already be
    // dispatched while it waits for queue space
    auto pending = PendingResponse{
        .id      = id,
        .host_id = host_id,
        .resp    = resp,
    };
    pending_response = &pending;
    defer { pending_response = nullptr; };

    const auto packet = net::AutoPacket(net::packet_alloc(tx_headroom));
    co_ensure(packet.get() != nullptr);

    auto w = net::PacketWriter(*packet);
    co_ensure(w.append_obj(CommandHeader{
        .flags      = CommandFlag::Req,
        .message_id = id,
        .len        = u16(req.size()),
        .host_id    = host_id,
        .vif_id     = vif,
    }));
    co_ensure(w.append_span(req));
    co_ensure(co_await yaps_tx(SkbChan::Command, *packet));

    co_await coop::wait_for_event(response_event, response_timeout_us);
    co_ensure(pending.done, "command response timeout");
    if(pending.status != 0) {
        print<"halow: command 0x{04x} failed with status {}\n">(id, i32(pending.status));
        co_return noxx::nullopt;
    }
    if(resp_vif != nullptr) {
        *resp_vif = pending.vif;
    }
    co_return usize(pending.copy_len);
}

auto pop_event() -> noxx::Optional<Event> {
    if(event_count == 0) {
        return noxx::nullopt;
    }
    auto event = event_ring[event_head];
    event_head = (event_head + 1) % event_ring_size;
    event_count -= 1;
    return event;
}

auto rx_desynced() -> bool {
    return desynced;
}

auto rx_task() -> coop::Async<bool> {
    constexpr auto error_value = false;

    auto rx_errors = u32(0);
    while(true) {
        co_await coop::wait_for_event(chip_irq_event);

        // ack the chip interrupt before draining: frames arriving mid-drain
        // re-assert the (level-held) irq line and wake us again
        const auto sts_o = read_u32(Reg::Int1Sts);
        if(!sts_o || !write_u32(Reg::Int1Clr, *sts_o)) {
            print<"halow: chip irq status access failed\n">();
            co_await coop::sleep_ms(rx_error_backoff_ms);
            continue;
        }
        if(*sts_o & Int1::FcPageFreed) {
            notify_tx_space();
        }

        // drain the from-chip stream
        while(true) {
            auto rx_o = yaps_rx();
            if(!rx_o) {
                // a run of rx errors means the stream desynced; stop instead of
                // spinning on the stubbornly asserted irq line
                rx_errors += 1;
                if(rx_errors >= rx_error_limit) {
                    desynced = true;
                    co_ensure(false, "rx stream desynced (reboot required)");
                }
                co_await coop::sleep_ms(rx_error_backoff_ms);
                break;
            }
            if(!*rx_o) {
                break; // stream empty
            }
            rx_errors = 0;
            dispatch_rx(noxx::move(*rx_o));
        }
    }
}
} // namespace halow
