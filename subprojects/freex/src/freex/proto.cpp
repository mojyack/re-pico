#include "proto.hpp"
#include "crc.hpp"

namespace freex {
namespace {
// the response payload is built in place: tx = length(2) command(1) sequence(1) status(1) data
constexpr auto tx_data_offset = 5;
constexpr auto tx_data_max    = proto_max_payload - 1;
} // namespace

auto Proto::send_response(const u8 command, const u8 sequence, u8 status, usize size) -> void {
    if(size > tx_data_max) {
        status = Status::BadFrame;
        size   = 0;
    }
    noxx::store_le<u16>(tx.data, u16(2 + 1 + size));
    tx[2]           = command;
    tx[3]           = sequence;
    tx[4]           = status;
    const auto body = tx_data_offset + size;
    noxx::store_le<u16>(tx.data + body, crc16(crc16_init, {tx.data, body}));
    platform::send({tx.data, body + 2});
}

auto Proto::handle_request(const u8 command, const u8 sequence, noxx::SpanReader& payload) -> void {
    auto out    = noxx::SpanWriter(noxx::Span<u8>{tx.data + tx_data_offset, tx_data_max});
    auto status = u8(Status::Ok);
    auto action = PlatformAction::None;

    switch(command) {
    case Command::Info:
        if(!platform::info(out)) {
            status = Status::Busy;
        }
        break;
    case Command::Echo:
        // the response has one byte less room (status)
        if(!out.append_span({payload.buf.data, payload.buf.size})) {
            status = Status::BadParameter;
        }
        break;
    case Command::Reboot:
        action = PlatformAction::Reboot;
        break;
    case Command::EnterDownloadMode:
        action = PlatformAction::EnterDownloadMode;
        break;
    case Command::PowerOff:
        action = PlatformAction::PowerOff;
        break;
    case Command::HidReport:
        if(payload.buf.size < 1) {
            status = Status::BadParameter;
        } else {
            status = platform::hid_report(payload.buf.data[0], {payload.buf.data + 1, payload.buf.size - 1});
        }
        break;
    case Command::ConfigRead:
    case Command::ConfigWrite:
    case Command::ConfigCommit:
    case Command::ConfigReset:
        status = platform::config(command, payload, out);
        break;
    case Command::Ble:
        status = platform::ble(payload, out);
        break;
    case Command::Led:
        status = platform::led(payload, out);
        break;
    case Command::Profile:
        status = platform::profile(payload, out);
        break;
    case Command::Power:
        status = platform::power(payload, out);
        break;
    case Command::Body:
        status = platform::body(payload, out);
        break;
    default:
        status = Status::UnknownCommand;
        break;
    }
    // the only action parameter: enter_download_mode's optional method byte
    auto arg       = u8(0);
    auto param_bad = payload.buf.size != 0;
    if(action == PlatformAction::EnterDownloadMode && payload.buf.size == 1) {
        arg       = payload.buf.data[0];
        param_bad = arg >= DownloadMethod::Count;
    }
    if(action != PlatformAction::None) {
        if(param_bad) {
            status = Status::BadParameter;
            action = PlatformAction::None;
        } else if(!platform::action_allowed(action)) {
            status = Status::Unsupported;
            action = PlatformAction::None;
        }
    }
    const auto with_data = status == Status::Ok || status == Status::BadConfig;
    send_response(command, sequence, status, with_data ? tx_data_max - out.buf.size : 0);
    if(action != PlatformAction::None) {
        platform::action(action, arg);
    }
}

// try to take one frame from the start of the buffer; returns the bytes consumed (0: need more)
auto Proto::parse_one() -> usize {
    if(len < 2) {
        return 0;
    }
    const auto length = usize(noxx::load_le<u16>(buf.data));
    if(length < 2 || length > 2 + proto_max_payload) {
        // cannot be a frame: answer once and drop everything received so far
        frames_bad += 1;
        send_response(0, 0, Status::BadFrame, 0);
        return len;
    }
    const auto total = 2 + length + 2;
    if(len < total) {
        return 0;
    }
    const auto command  = buf[2];
    const auto sequence = buf[3];
    if(noxx::load_le<u16>(buf.data + 2 + length) != crc16(crc16_init, {buf.data, 2 + length})) {
        frames_bad += 1;
        send_response(command, sequence, Status::BadCrc, 0);
        return total;
    }
    frames_ok += 1;
    auto payload = noxx::SpanReader(noxx::Span<const u8>{buf.data + 4, length - 2});
    handle_request(command, sequence, payload);
    return total;
}

auto Proto::feed(noxx::Span<const u8> data, const u32 now_ms) -> void {
    if(len != 0 && now_ms - last_rx_ms > proto_idle_reset_ms) {
        len = 0;
    }
    last_rx_ms = now_ms;
    while(data.size() > 0) {
        auto n = buf.size() - len;
        n      = n < data.size() ? n : data.size();
        noxx::memcpy(buf.data + len, data.data, n);
        len += n;
        data = data.subspan(n);
        while(true) {
            const auto used = parse_one();
            if(used == 0) {
                break;
            }
            for(auto i = used; i < len; i += 1) {
                buf[i - used] = buf[i];
            }
            len -= used;
        }
    }
}
} // namespace freex
