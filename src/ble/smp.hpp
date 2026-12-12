// the security manager as the responder (core 3.H): le secure connections with just works (no input, no
// output), bonding, the central's identity key received; legacy pairing is refused
#pragma once
#include <noxx/int.hpp>

namespace ble::smp {
// a new connection
auto reset() -> void;
// one slice (~16 doublings) of the p-256 work: the key pair of the next pairing, the dhkey of the running
// one. true: more to do (busy())
auto work() -> bool;
auto busy() -> bool;
// a frame on the smp channel
auto handle(const u8* data, usize len) -> void;
// the long term key of the pairing that waits for the encryption. false: no pairing
auto pairing_ltk(u8 (&ltk)[16]) -> bool;
// the encryption started (both directions). true: with the keys of the pairing
auto encrypted() -> bool;
// ask the central to encrypt (or pair): bonding, secure connections, no mitm
auto security_request() -> bool;
} // namespace ble::smp
