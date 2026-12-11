// framing, crc, errors, idle reset, actions
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "freex/crc.hpp"
#include "freex/proto.hpp"

using namespace freex;

namespace {
u8    sent[16][600];
usize sent_size[16];
int   sent_count;
int   action_count;
auto  last_action   = PlatformAction::None;
auto  last_arg      = u8(0);
auto  allow_actions = true;
auto  hid_id        = u8(0);
auto  hid_size      = usize(0);
auto  config_cmd    = u8(0);
auto  config_size   = usize(0);

auto make_frame(u8* const buf, const u8 command, const u8 seq, const void* const payload, const usize size) -> usize {
    noxx::store_le<u16>(buf, u16(2 + size));
    buf[2] = command;
    buf[3] = seq;
    if(size != 0) {
        memcpy(buf + 4, payload, size);
    }
    noxx::store_le<u16>(buf + 4 + size, crc16(crc16_init, {buf, 4 + size}));
    return 4 + size + 2;
}

// check the response frame i: command, seq, status; returns the data part
auto check_response(const int i, const u8 command, const u8 seq, const u8 status, usize* const data_size = nullptr) -> const u8* {
    assert(i < sent_count);
    const auto f = sent[i];
    const auto n = sent_size[i];
    assert(n >= 7);
    const auto length = usize(noxx::load_le<u16>(f));
    assert(length + 4 == n);
    assert(f[2] == command);
    assert(f[3] == seq);
    if(f[4] != status) {
        fprintf(stderr, "resp %d: cmd %02x seq %d status %d, expected %d\n", i, f[2], f[3], f[4], status);
    }
    assert(f[4] == status);
    assert(noxx::load_le<u16>(f + n - 2) == crc16(crc16_init, {f, n - 2}));
    if(data_size != nullptr) {
        *data_size = length - 3;
    }
    return f + 5;
}

auto reset() -> void {
    sent_count    = 0;
    action_count  = 0;
    last_action   = PlatformAction::None;
    last_arg      = 0xff;
    allow_actions = true;
}

auto feed(Proto& proto, const u8* const data, const usize size, const u32 now) -> void {
    proto.feed({data, size}, now);
}
} // namespace

namespace freex::platform {
auto send(const noxx::Span<const u8> frame) -> void {
    assert(sent_count < 16 && frame.size() <= sizeof(sent[0]));
    memcpy(sent[sent_count], frame.data, frame.size());
    sent_size[sent_count] = frame.size();
    sent_count += 1;
}

auto info(noxx::SpanWriter& out) -> bool {
    return out.append_obj<u8>(0x42) && out.append_obj<u32>(0x11223344);
}

auto action_allowed(PlatformAction /*action*/) -> bool {
    return allow_actions;
}

auto action(const PlatformAction action, const u8 arg) -> void {
    action_count += 1;
    last_action = action;
    last_arg    = arg;
}

auto hid_report(const u8 report_id, const noxx::Span<const u8> report) -> u8 {
    hid_id   = report_id;
    hid_size = report.size();
    return report_id == 1 && report.size() == 8 ? Status::Ok : Status::BadParameter;
}

auto ble(noxx::SpanReader& /*payload*/, noxx::SpanWriter& /*out*/) -> u8 {
    return Status::Unsupported;
}

auto led(noxx::SpanReader& /*payload*/, noxx::SpanWriter& /*out*/) -> u8 {
    return Status::Unsupported;
}

auto profile(noxx::SpanReader& /*payload*/, noxx::SpanWriter& /*out*/) -> u8 {
    return Status::Unsupported;
}

auto power(noxx::SpanReader& /*payload*/, noxx::SpanWriter& /*out*/) -> u8 {
    return Status::Unsupported;
}

auto body(noxx::SpanReader& /*payload*/, noxx::SpanWriter& /*out*/) -> u8 {
    return Status::Unsupported;
}

auto config(const u8 command, noxx::SpanReader& payload, noxx::SpanWriter& out) -> u8 {
    config_cmd  = command;
    config_size = payload.buf.size;
    if(command == Command::ConfigCommit) {
        // as config.cpp: bad config carries the error and the offset
        out.append_obj<u8>(5);
        out.append_obj<u16>(0x1234);
        return Status::BadConfig;
    }
    out.append_obj<u8>(0xab);
    return command == Command::ConfigReset ? Status::StorageError : Status::Ok;
}
} // namespace freex::platform

auto main() -> int {
    static auto proto = Proto();
    u8          buf[700];
    auto        n  = usize(0);
    auto        dn = usize(0);

    assert(crc16(crc16_init, {(const u8*)"123456789", 9}) == 0x29b1);
    assert(crc32(0, {(const u8*)"123456789", 9}) == 0xcbf43926);

    // info
    reset();
    n = make_frame(buf, Command::Info, 7, nullptr, 0);
    feed(proto, buf, n, 0);
    auto d = check_response(0, Command::Info, 7, Status::Ok, &dn);
    assert(dn == 5 && d[0] == 0x42 && d[1] == 0x44 && d[4] == 0x11);

    // byte by byte, two frames back to back, echo
    reset();
    const u8 hello[] = "hello";
    n                = make_frame(buf, Command::Echo, 1, hello, 5);
    n += make_frame(buf + n, Command::Echo, 2, hello, 3);
    for(auto i = usize(0); i < n; i += 1) {
        feed(proto, buf + i, 1, u32(i));
    }
    assert(sent_count == 2);
    d = check_response(0, Command::Echo, 1, Status::Ok, &dn);
    assert(dn == 5 && memcmp(d, "hello", 5) == 0);
    d = check_response(1, Command::Echo, 2, Status::Ok, &dn);
    assert(dn == 3 && memcmp(d, "hel", 3) == 0);

    // bad crc -> BadCrc with the command and sequence, next frame still works
    reset();
    n = make_frame(buf, Command::Info, 9, nullptr, 0);
    buf[n - 1] ^= 0xff;
    feed(proto, buf, n, 1000);
    check_response(0, Command::Info, 9, Status::BadCrc);
    n = make_frame(buf, Command::Info, 10, nullptr, 0);
    feed(proto, buf, n, 1001);
    check_response(1, Command::Info, 10, Status::Ok);
    assert(proto.frames_bad == 1);

    // hid_report: id + data to the platform, its status back; empty -> BadParameter
    reset();
    const u8 report[9] = {1, 0, 0, 4};
    n                  = make_frame(buf, Command::HidReport, 5, report, 9);
    feed(proto, buf, n, 1500);
    check_response(0, Command::HidReport, 5, Status::Ok, &dn);
    assert(dn == 0 && hid_id == 1 && hid_size == 8 && action_count == 0);
    n = make_frame(buf, Command::HidReport, 6, report, 3);
    feed(proto, buf, n, 1501);
    check_response(1, Command::HidReport, 6, Status::BadParameter);
    n = make_frame(buf, Command::HidReport, 7, nullptr, 0);
    feed(proto, buf, n, 1502);
    check_response(2, Command::HidReport, 7, Status::BadParameter);

    // config_*: to the platform; data with ok and bad config, not with other errors
    reset();
    n = make_frame(buf, Command::ConfigRead, 1, report, 4);
    feed(proto, buf, n, 1600);
    d = check_response(0, Command::ConfigRead, 1, Status::Ok, &dn);
    assert(config_cmd == Command::ConfigRead && config_size == 4 && dn == 1 && d[0] == 0xab);
    n = make_frame(buf, Command::ConfigCommit, 2, report, 2);
    feed(proto, buf, n, 1601);
    d = check_response(1, Command::ConfigCommit, 2, Status::BadConfig, &dn);
    assert(dn == 3 && d[0] == 5 && d[1] == 0x34 && d[2] == 0x12);
    n = make_frame(buf, Command::ConfigReset, 3, nullptr, 0);
    feed(proto, buf, n, 1602);
    check_response(2, Command::ConfigReset, 3, Status::StorageError, &dn);
    assert(dn == 0 && action_count == 0);

    // unknown command
    reset();
    n = make_frame(buf, 0x7e, 3, nullptr, 0);
    feed(proto, buf, n, 2000);
    check_response(0, 0x7e, 3, Status::UnknownCommand);

    // impossible length -> BadFrame, buffer dropped
    reset();
    buf[0] = 0xff;
    buf[1] = 0xff;
    feed(proto, buf, 2, 3000);
    check_response(0, 0, 0, Status::BadFrame);
    assert(proto.len == 0);

    // a partial frame is dropped after the idle time
    reset();
    n = make_frame(buf, Command::Info, 4, nullptr, 0);
    feed(proto, buf, 3, 4000);
    feed(proto, buf, n, 4000 + proto_idle_reset_ms + 1);
    assert(sent_count == 1);
    check_response(0, Command::Info, 4, Status::Ok);
    // ... but not before
    reset();
    feed(proto, buf, 3, 5000);
    feed(proto, buf + 3, n - 3, 5000 + proto_idle_reset_ms);
    assert(sent_count == 1);

    // actions: response first, then the action; payload not allowed; refused by the platform
    reset();
    n = make_frame(buf, Command::EnterDownloadMode, 5, nullptr, 0);
    feed(proto, buf, n, 6000);
    check_response(0, Command::EnterDownloadMode, 5, Status::Ok);
    assert(action_count == 1 && last_action == PlatformAction::EnterDownloadMode && last_arg == 0);
    // optional method byte: known values only
    reset();
    const u8 method     = DownloadMethod::Cleanup;
    const u8 bad_method = DownloadMethod::Count;
    n                   = make_frame(buf, Command::EnterDownloadMode, 5, &method, 1);
    feed(proto, buf, n, 6000);
    check_response(0, Command::EnterDownloadMode, 5, Status::Ok);
    assert(action_count == 1 && last_arg == DownloadMethod::Cleanup);
    reset();
    n = make_frame(buf, Command::EnterDownloadMode, 5, &bad_method, 1);
    feed(proto, buf, n, 6000);
    check_response(0, Command::EnterDownloadMode, 5, Status::BadParameter);
    assert(action_count == 0);
    reset();
    n = make_frame(buf, Command::EnterDownloadMode, 5, hello, 2);
    feed(proto, buf, n, 6000);
    check_response(0, Command::EnterDownloadMode, 5, Status::BadParameter);
    assert(action_count == 0);
    reset();
    n = make_frame(buf, Command::PowerOff, 5, nullptr, 0);
    feed(proto, buf, n, 6000);
    check_response(0, Command::PowerOff, 5, Status::Ok);
    assert(action_count == 1 && last_action == PlatformAction::PowerOff && last_arg == 0);
    reset();
    n = make_frame(buf, Command::PowerOff, 5, hello, 1);
    feed(proto, buf, n, 6000);
    check_response(0, Command::PowerOff, 5, Status::BadParameter);
    assert(action_count == 0);
    reset();
    n = make_frame(buf, Command::Reboot, 6, hello, 1);
    feed(proto, buf, n, 7000);
    check_response(0, Command::Reboot, 6, Status::BadParameter);
    assert(action_count == 0);
    reset();
    allow_actions = false;
    n             = make_frame(buf, Command::Reboot, 7, nullptr, 0);
    feed(proto, buf, n, 8000);
    check_response(0, Command::Reboot, 7, Status::Unsupported);
    assert(action_count == 0);

    // largest echo fits, one more byte does not (response has the status byte)
    reset();
    u8 big[proto_max_payload];
    memset(big, 0x5a, sizeof(big));
    n = make_frame(buf, Command::Echo, 8, big, proto_max_payload - 1);
    feed(proto, buf, n, 9000);
    check_response(0, Command::Echo, 8, Status::Ok, &dn);
    assert(dn == proto_max_payload - 1);
    n = make_frame(buf, Command::Echo, 9, big, proto_max_payload);
    feed(proto, buf, n, 9001);
    check_response(1, Command::Echo, 9, Status::BadParameter);

    printf("proto: ok\n");
    return 0;
}
