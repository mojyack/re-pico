// the device configuration: the blob in use, the staging buffer of the protocol and the a/b store
//
// protocol commands (payloads little endian; proto.hpp numbers):
//   config_read   u16 offset, u16 length -> u16 total size of the blob in use, then its bytes
//                 [offset, offset + length) (shorter at the end). offset > size: bad parameter.
//   config_write  u16 offset, data -> into the staging buffer (blob_max_size).
//   config_commit u16 size -> validates staging[0, size); bad config: u8 BlobError, u16 offset of
//                 the first bad field. valid: stored (a/b, storage error if that fails: nothing
//                 changes), then applied at once; response: u32 store sequence.
//   config_reset  -> both store sectors erased, the built-in default applied.
// applying calls platform::config_changing() first (release every key: the keymap is rewritten in place).
#pragma once
#include <noxx/buf-reader.hpp>
#include <noxx/buf-writer.hpp>

#include "blob.hpp"
#include "store.hpp"

namespace freex {
enum class ConfigSource : u8 {
    Default, // built-in (nothing stored, or nothing valid)
    Stored,
};

struct Config {
    Store                                  store    = {};
    ConfigSource                           source   = ConfigSource::Default;
    u16                                    size     = 0; // of active
    noxx::Array<u8, blob_max_size>         active   = {};
    noxx::Array<u8, blob_max_size>         staging  = {};
    Keymap                                 keymap   = {}; // decoded active blob, used by the engine
    noxx::Array<MacroStep, blob_max_steps> steps    = {};
    Settings                               settings = {}; // decoded active blob: keycap lights, globals

    // load the newest valid stored blob, else the built-in default; keymap / settings are ready afterwards
    auto init(u32 sector_a, u32 sector_b) -> void;
    // a config_* request (Command::Config*); returns a Status, response data in out
    auto command(u8 command, noxx::SpanReader& payload, noxx::SpanWriter& out) -> u8;

  private:
    auto use_default() -> void;
    auto cmd_read(noxx::SpanReader& payload, noxx::SpanWriter& out) -> u8;
    auto cmd_write(noxx::SpanReader& payload) -> u8;
    auto cmd_commit(noxx::SpanReader& payload, noxx::SpanWriter& out) -> u8;
    auto cmd_reset(noxx::SpanReader& payload) -> u8;
};

namespace platform {
// the keymap is about to be rewritten: release every key, stop the players
auto config_changing() -> void;
} // namespace platform
} // namespace freex
