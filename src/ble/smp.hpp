// the security manager as the responder (core 3.H): le secure connections with just works (no input, no
// output), bonding, the central's identity key received; legacy pairing is refused
#pragma once
#include <noxx/int.hpp>

namespace ble::smp {
// a new connection
auto reset() -> void;
// a frame on the smp channel
auto handle(const u8* data, usize len) -> void;
// the long term key of the pairing that waits for the encryption. false: no pairing
auto pairing_ltk(u8 (&ltk)[16]) -> bool;
// the encryption started (both directions)
auto encrypted() -> void;
} // namespace ble::smp
