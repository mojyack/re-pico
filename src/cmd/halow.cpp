#include <coop/promise.hpp>
#include <coop/runner.hpp>
#include <coop/task-handle.hpp>
#include <coop/timer.hpp>
#include <halow/command.hpp>
#include <halow/connect.hpp>
#include <halow/firmware.hpp>
#include <halow/halow.hpp>
#include <halow/host-table.hpp>
#include <halow/platform.hpp>
#include <halow/scan.hpp>
#include <halow/yaps.hpp>
#include <net/packet.hpp>
#include <noxx/array.hpp>
#include <noxx/charconv.hpp>

#include "../console.hpp"
#include "cmd.hpp"

#include <noxx/assert.hpp>

namespace cmd {
namespace {
auto halow_host_table = noxx::Optional<::halow::HostTable>(); // parsed by `halow init`

// halow firmware store flashed with the bootloader (make flash-boot)
const auto& halow_fw_store = *(const ::halow::FwStore*)CONFIG_HALOW_FW_STORE_ADDR;

auto halow_rx_handle = coop::TaskHandle(); // rx pump, started by `halow init`

auto hexdump(const u8* const data, const usize size) -> coop::Async<bool> {
    constexpr auto error_value = false;

    for(auto i = usize(0); i < size; i += 16) {
        co_ensure(co_await con.printf<"{04x}:">(u32(i)));
        for(auto c = i; c < i + 16 && c < size; c += 1) {
            co_ensure(co_await con.printf<" {02x}">(data[c]));
        }
        co_await con.print("\n");
    }
    co_return true;
}

auto halow_cmd(const Args elms) -> coop::Async<bool> {
    constexpr auto error_value = false;

    co_ensure(elms.size() >= 2);
    if(elms[1] == "init") {
        // init pins
        co_ensure(prepare_pins_for_halow());
        co_ensure(co_await halow::init());
        co_await con.print("chip initialized\n");

        // download firmware blob and bcf
        co_unwrap(id, halow::read_u32(halow::Reg::ChipID));
        co_ensure(co_await con.printf<"halow chip id 0x{08x}\n">(id));
        co_unwrap(fw, co_await halow::load_firmware(halow_fw_store));
        co_ensure(co_await con.printf<"halow host table 0x{08x} magic 0x{08x} fw {}.{}.{}\n">(
            fw.host_table_ptr, fw.magic,
            halow::version_major(fw.version),
            halow::version_minor(fw.version),
            halow::version_patch(fw.version)));
        if(fw.magic != halow::host_magic) {
            co_await con.print("halow magic mismatch, firmware did not boot\n");
        } else {
            co_await con.print("halow firmware booted\n");
        }

        // start command channel
        co_unwrap(ptr, halow::host_table_ptr());
        co_unwrap(table, halow::parse_host_table(ptr));
        co_ensure(halow::init_yaps(table.yaps));
        halow_host_table.emplace(table);
        // from-chip pump: sleeps on the irq line and demuxes the yaps stream
        halow_rx_handle.cancel(); // re-init replaces a previous pump
        co_ensure((co_await coop::reveal_runner())->push_task(halow::rx_task(), &halow_rx_handle));
        co_ensure(co_await con.printf<"halow fw flags 0x{08x} yaps ysl 0x{08x} yds 0x{08x} status 0x{08x}\n">(
            table.firmware_flags, table.yaps.ysl_addr, table.yaps.yds_addr, table.yaps.status_regs_addr));
        co_ensure(co_await con.printf<"halow cmd queue {} pool {} pages, reserved page size {}\n">(
            table.yaps.tc_cmd_q_size, table.yaps.tc_cmd_pool_size, table.yaps.reserved_page_size));
        co_await con.print("halow command channel ready\n");
    } else if(elms[1] == "ver") {
        auto resp = noxx::Array<u8, 132>();
        co_unwrap(len, co_await halow::send_command(halow::CommandId::GetVersion, {nullptr, 0}, {resp.data, resp.size()}));
        co_ensure(len >= 4, "short version response");
        auto str_len = usize(u32(resp[0]) | u32(resp[1]) << 8 | u32(resp[2]) << 16 | u32(resp[3]) << 24);
        str_len      = str_len < len - 4 ? str_len : len - 4;
        while(str_len > 0 && resp[4 + str_len - 1] == '\0') { // fw counts the terminator
            str_len -= 1;
        }
        co_ensure(co_await con.printf<"halow firmware version '{}'\n">(noxx::StringView((const char*)resp.data + 4, str_len)));
    } else if(elms[1] == "tx") {
        auto len = u32(64);
        if(elms.size() >= 3) {
            co_unwrap(v, noxx::from_chars<u32>(elms[2]));
            len = v;
        }
        const auto packet = net::AutoPacket(net::packet_alloc(halow::tx_headroom));
        co_ensure(packet);
        co_unwrap(body, packet->append(len), "payload too long");
        for(auto i = u32(0); i < len; i += 1) {
            (&body)[i] = i;
        }
        auto status = halow::YapsStatus();
        co_ensure(co_await halow::read_status(status));
        co_ensure(co_await con.printf<"tx queue before: {} pkts, {} pool pages\n">(status.regs[halow::YapsStatus::TcTxPkts], status.regs[halow::YapsStatus::TcTxPoolPages]));
        const auto sent = co_await halow::yaps_tx(halow::SkbChan::Loopback, *packet);
        co_ensure(sent);
        co_await coop::sleep_ms(10);
        co_ensure(co_await halow::read_status(status));
        co_ensure(co_await con.printf<"tx queue after:  {} pkts, {} pool pages\n">(
            status.regs[halow::YapsStatus::TcTxPkts], status.regs[halow::YapsStatus::TcTxPoolPages]));
        co_unwrap(ptr, halow::host_table_ptr());
        co_unwrap(magic, halow::read_u32(ptr));
        co_ensure(co_await con.printf<"fw health: magic 0x{08x} ({})\n">(magic, magic == halow::host_magic ? "ok" : "WEDGED"));
    } else if(elms[1] == "rx") {
        const auto packet = net::AutoPacket(halow::pop_rx_backlog());
        if(!packet) {
            co_await con.print("no frame pending\n");
        } else {
            const auto hdr = halow::parse_skb_header(*packet);
            if(hdr != nullptr) {
                co_ensure(co_await con.printf<"frame chan 0x{02x} len {} offset {} rssi {} freq {}00khz\n">(hdr->channel, hdr->len, hdr->offset, i16(hdr->rx_status.rssi), hdr->rx_status.freq_100khz));
            }
            co_await hexdump(packet->data(), packet->len);
        }
    } else if(elms[1] == "scan") {
        co_ensure(halow_host_table, "run halow cmd first");
        const auto ssid    = elms.size() >= 3 ? elms[2] : noxx::StringView();
        auto       results = noxx::Array<halow::ScanResult, 8>();
        co_unwrap(count, co_await halow::scan((*halow_host_table).mac, ssid, results));
        for(auto i = usize(0); i < count; i += 1) {
            const auto& res = results[i];
            co_ensure(co_await con.printf<"{} rssi {} freq {}00khz bcnint {} '{}'\n">(res.bssid, res.rssi, res.freq_100khz, res.beacon_interval, noxx::StringView((const char*)res.ssid, res.ssid_len)));
        }
        co_ensure(co_await con.printf<"{} access points found\n">(count));
    } else if(elms[1] == "connect") {
        co_ensure(halow_host_table, "run halow cmd first");
        co_ensure(elms.size() >= 3, "usage: halow connect <ssid> [password]");
        const auto password = elms.size() >= 4 ? elms[3] : noxx::StringView();
        co_ensure(co_await halow::connect((*halow_host_table).mac, elms[2], password));
        const auto& link = halow::link_status();
        co_ensure(co_await con.printf<"connected to {} aid {} on {}khz\n">(link.bssid, link.aid, link.freq_khz));
    } else if(elms[1] == "disconnect") {
        co_ensure(co_await halow::disconnect());
        co_await con.print("disconnected\n");
    } else if(elms[1] == "keepalive") {
        co_ensure(co_await halow::send_keepalive());
        co_await con.print("keepalive sent\n");
    } else if(elms[1] == "link") {
        const auto& link = halow::link_status();
        if(!link.up) {
            co_await con.print(halow::link_desynced() ? "link down (rx desynced, reboot required)\n" : "link down\n");
        } else {
            co_ensure(co_await con.printf<"link up: bssid {} aid {} {}khz\n">(link.bssid, link.aid, link.freq_khz));
        }
    } else if(elms[1] == "stat") {
        auto status = halow::YapsStatus();
        co_ensure(co_await halow::read_status(status));
        constexpr auto names = noxx::to_array({
            "tc tx pool pages",
            "tc cmd pool pages",
            "tc beacon pool pages",
            "tc mgmt pool pages",
            "fc rx pool pages",
            "fc resp pool pages",
            "fc tx-sts pool pages",
            "fc aux pool pages",
            "tc tx pkts",
            "tc cmd pkts",
            "tc beacon pkts",
            "tc mgmt pkts",
            "fc pkts",
            "fc done pkts",
            "fc rx bytes",
            "tc crc fail",
            "ysl status",
            "lock",
        });
        for(auto i = u32(0); i < halow::YapsStatus::Count; i += 1) {
            co_ensure(co_await con.printf<"  {}: {}\n">(names[i], status.regs[i]));
        }
        co_ensure(co_await con.printf<"packet pool: {} free\n">(net::packet_pool_avail()));
    } else {
        co_ensure(false, "invalid halow command");
    }
    co_return true;
}

auto mac_cmd(const Args /*elms*/) -> coop::Async<bool> {
    constexpr auto error_value = false;

    co_ensure(halow_host_table, "run halow cmd first");
    const auto& mac = (*halow_host_table).mac;
    co_ensure(co_await con.printf<"{}\n">(mac));
    co_return true;
}

const Command commands[] = {
    {"halow", R"(  halow ...         control mm8108
    halow init                       init pins, download firmwares, start command channel
    halow ver                        query firmware version over command channel
    halow tx [len]                   send a dummy loopback frame over the yaps tx queue
    halow rx                         pop one pending from-chip frame and hexdump it
    halow stat                       dump the yaps status register block
    halow scan [ssid]                scan for s1g access points
    halow connect <ssid> [password]  associate (open, or WPA3-SAE with a password)
    halow disconnect                 deauthenticate and tear the link down
    halow link                       print link status
    halow keepalive                  send a qos-null keepalive to the ap
)",
     halow_cmd},
    {"mac", "  mac               print halow mac address\n", mac_cmd},
};
} // namespace

const Table halow_table = {commands, sizeof(commands) / sizeof(commands[0])};
} // namespace cmd
