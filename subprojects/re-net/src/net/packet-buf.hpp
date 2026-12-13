#pragma once
#include <noxx/buf-reader.hpp> // brings noxx::forward, which buf-writer.hpp uses without including
#include <noxx/buf-writer.hpp>

#include "packet.hpp"

namespace net {
struct PacketBuffer {
    Packet* packet;

    auto alloc(const usize len) -> u8* {
        return packet->append(len);
    }

    PacketBuffer(Packet& packet)
        : packet(&packet) {
    }
};

using PacketWriter = noxx::BufWriter<PacketBuffer>;
} // namespace net
