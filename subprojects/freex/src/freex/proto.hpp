// configuration protocol: framing and dispatch, the platform supplies the platform::* functions below
//
// frame (both directions, little endian):
//   u16 length | u8 command | u8 sequence | payload | u16 crc-16
//   length = 2 + payload size (command .. payload); crc-16/ccitt-false over length .. payload.
// response: same command and sequence; payload = u8 status | data. data only with status ok, and with
// bad config (the error and its offset, config.hpp).
// the parser restarts after proto_idle_reset_ms without input, so a broken frame never blocks the
// next one for long.
#pragma once
#include <noxx/array.hpp>
#include <noxx/buf-reader.hpp>
#include <noxx/buf-writer.hpp>
#include <noxx/endian.hpp>

namespace freex {
constexpr auto proto_max_payload   = 512;
constexpr auto proto_idle_reset_ms = 100;

struct Command {
    enum : u8 {
        Info              = 0x01,
        Reboot            = 0x02,
        EnterDownloadMode = 0x03,
        Echo              = 0x04,
        PowerOff          = 0x05,
        HidReport         = 0x06, // test: u8 report id + report bytes, sent as they are
        ConfigRead        = 0x07, // config.hpp
        ConfigWrite       = 0x08,
        ConfigCommit      = 0x09,
        ConfigReset       = 0x0a,
        Ble               = 0x0b, // u8 op + arguments (BleOp); response: ble status
        Led               = 0x0c, // u8 op (LedOp) + arguments; response: led state
        Profile           = 0x0d, // [u8 profile]: set the current host slot's profile; response: profiles
        Power             = 0x0e, // u8 op (PowerOp) + arguments; response: power statistics
        Body              = 0x0f, // [u8 colour]: store the body colour; response: u8 colour (0 = not set)
    };
};

struct Status {
    enum : u8 {
        Ok             = 0x00,
        BadFrame       = 0x01,
        BadCrc         = 0x02,
        UnknownCommand = 0x03,
        BadParameter   = 0x04,
        BadConfig      = 0x05,
        Busy           = 0x06,
        StorageError   = 0x07,
        Unsupported    = 0x08, // known command, not possible on this transport / now
    };
};

// actions run by the platform after the response has been sent
enum class PlatformAction : u8 {
    None,
    Reboot,
    EnterDownloadMode,
    PowerOff, // soft-off, also with usb power (test: wake-up by a key / unplugging)
};

// Command::Ble operations
struct BleOp {
    enum : u8 {
        Status = 0, // nothing changes
        Output = 1, // u8 mode: 0 auto (usb while configured, else ble), 1 ble even with usb (test)
        Pair   = 2, // forget the current slot's host, advertise for a new one
        Slot   = 3, // u8 slot: switch the host slot (free3: until the slide switch moves)
        Count,
    };
};

// Command::Led operations
struct LedOp {
    enum : u8 {
        Status = 0, // nothing changes
        Auto   = 1, // the firmware drives the leds (status display)
        Raw    = 2, // test: r, g, b per led in chain order (all of them), kept until Auto
        Shot   = 3, // test: u8 one-shot pattern (LightsShot of lights.hpp), back to Auto
        Count,
    };
};

// Command::Power operations
struct PowerOp {
    enum : u8 {
        Status   = 0, // nothing changes
        IdleScan = 1, // test: u16 key scan period (ms) while idle, until reboot (0: the default)
        Rest     = 2, // test: enter the usb rest now (busy without usb power)
        Count,
    };
};

// optional parameter of enter_download_mode (one byte; no payload = Default)
struct DownloadMethod {
    enum : u8 {
        Default = 0, // reset first, enter the rom from the early start-up
        Direct  = 1, // diagnostic: enter the rom from the running firmware
        Cleanup = 2, // diagnostic: as Direct, after stopping the watchdog and usb
        Count,
    };
};

struct Proto {
    noxx::Array<u8, 4 + proto_max_payload + 2> buf        = {}; // receive
    noxx::Array<u8, 4 + proto_max_payload + 2> tx         = {}; // response being built
    usize                                      len        = 0;
    u32                                        last_rx_ms = 0;
    u32                                        frames_ok  = 0;
    u32                                        frames_bad = 0;

    // feed received bytes; responses are sent from inside through platform::send
    auto feed(noxx::Span<const u8> data, u32 now_ms) -> void;

  private:
    auto send_response(u8 command, u8 sequence, u8 status, usize size) -> void;
    auto handle_request(u8 command, u8 sequence, noxx::SpanReader& payload) -> void;
    auto parse_one() -> usize;
};

namespace platform {
// send one complete frame
auto send(noxx::Span<const u8> frame) -> void;
// append the info record (Command::Info) to out
auto info(noxx::SpanWriter& out) -> bool;
// whether the action is possible on the transport the request came from
auto action_allowed(PlatformAction action) -> bool;
// schedule the action (after the response is out); arg: DownloadMethod for EnterDownloadMode, else 0
auto action(PlatformAction action, u8 arg) -> void;
// the requests below return a Status, the response data in out
// test: send a raw hid input report (bypasses the key engine)
auto hid_report(u8 report_id, noxx::Span<const u8> report) -> u8;
// Command::Ble: op in payload, the status record in out
auto ble(noxx::SpanReader& payload, noxx::SpanWriter& out) -> u8;
// Command::Led: op in payload, the led state in out
auto led(noxx::SpanReader& payload, noxx::SpanWriter& out) -> u8;
// Command::Profile: optional profile in payload
auto profile(noxx::SpanReader& payload, noxx::SpanWriter& out) -> u8;
// Command::Power: u8 op + arguments
auto power(noxx::SpanReader& payload, noxx::SpanWriter& out) -> u8;
// Command::Body: optional u8 body colour to store (an id for the host tools, opaque to the firmware)
auto body(noxx::SpanReader& payload, noxx::SpanWriter& out) -> u8;
// Command::Config* (config.hpp Config::command)
auto config(u8 command, noxx::SpanReader& payload, noxx::SpanWriter& out) -> u8;
} // namespace platform
} // namespace freex
