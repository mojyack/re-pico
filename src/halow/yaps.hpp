#pragma once
#include <coop/generator.hpp>
#include <net/packet.hpp>
#include <noxx/optional.hpp>
#include <noxx/span.hpp>

#include "host-table.hpp"
#include "skb.hpp"

// yaps stream datapath, the transport for every host<->firmware frame
// (see docs/yaps.md; ref morse_driver/mm8108/yaps-hw.c)
namespace halow {
constexpr auto tx_headroom = usize(4 + sizeof(SkbHeader)); // delimiter + skb header, required by yaps_tx

// yaps status register block, read as one chunk
// (ref yaps-hw.c struct morse_yaps_status_registers)
struct YapsStatus {
    enum : u32 {
        TcTxPoolPages = 0,
        TcCmdPoolPages,
        TcBeaconPoolPages,
        TcMgmtPoolPages,
        FcRxPoolPages,
        FcRespPoolPages,
        FcTxStsPoolPages,
        FcAuxPoolPages,
        TcTxPkts,
        TcCmdPkts,
        TcBeaconPkts,
        TcMgmtPkts,
        FcPkts,
        FcDonePkts,
        FcRxBytes,
        TcCrcFail,
        YslStatus,
        Lock,
        Count,
    };
    u32 regs[Count];
};

// remember the yaps stream layout and enable the chip's from-chip interrupts,
// must be called once after parse_host_table
auto init_yaps(const YapsTable& table) -> bool;

// read the status block, waiting out the firmware-held lock word
auto read_status(YapsStatus& status) -> coop::Async<bool>;

// send the packet payload as one frame on channel, waiting for chip queue
// space; the packet needs tx_headroom of headroom and is not freed.
// info fills the skb header tx_info fields, null leaves them zero
auto yaps_tx(u8 channel, net::Packet& packet, const SkbHeader::TxInfo* info = nullptr) -> coop::Async<bool>;

// pop one pending from-chip frame; the packet data starts at its skb header,
// validated against the frame. returns an empty packet if nothing is pending
auto yaps_rx() -> noxx::Optional<net::AutoPacket>;

// the skb header of a frame from yaps_rx
inline auto skb_header(const net::Packet& packet) -> const SkbHeader& {
    return *(const SkbHeader*)packet.data();
}

// the payload described by the skb header of a frame from yaps_rx
inline auto skb_payload(const net::Packet& packet) -> noxx::Span<const u8> {
    const auto& hdr = skb_header(packet);
    return {packet.data() + sizeof(SkbHeader) + hdr.offset, hdr.len};
}

// backlog of received air frames (fcs stripped) awaiting a consumer, bounded; push frees on overflow
auto push_rx_backlog(net::Packet* packet) -> void;
auto pop_rx_backlog() -> net::Packet*;

// pop the next backlog frame, suspending until rx_task queues one; an empty
// packet means the timeout expired
auto wait_rx(u64 timeout_us) -> coop::Async<net::AutoPacket>;

// wake a yaps_tx stalled on queue space; called by rx_task on the chip's
// pages-freed interrupt
auto notify_tx_space() -> void;
} // namespace halow
