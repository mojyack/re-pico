#pragma once
#include <coop/generator.hpp>
#include <net/mac-addr.hpp>
#include <net/packet.hpp>
#include <noxx/optional.hpp>
#include <noxx/span.hpp>
#include <noxx/string-view.hpp>

// sta connection: open or WPA3-SAE association and the ethernet-frame datapath
// (ref umac/connection/umac_connection.c, umac/datapath/umac_datapath.c)
namespace halow {
struct LinkStatus {
    u16          vif;
    u16          aid;
    net::MacAddr bssid;
    net::MacAddr mac;
    u32          freq_khz;
    bool         up        = false;
    bool         encrypted = false;
};

// scan for ssid and associate. with an empty password this is open
// authentication; with a password it runs WPA3-SAE (H2E) auth, the RSN 4-way
// handshake and installs the CCMP keys. on success a background maintenance
// task (link_task) is spawned that keeps the link alive, decodes incoming
// data frames and tears the link down on loss
auto connect(const net::MacAddr& mac, noxx::StringView ssid, noxx::StringView password = {}) -> coop::Async<bool>;

// deauthenticate and tear the interface down
auto disconnect() -> coop::Async<bool>;

auto link_status() -> const LinkStatus&;

// send an ethernet-format frame (dst mac + ethertype + payload) over the link
auto eth_tx(const net::MacAddr& dst, u16 ethertype, noxx::Span<const u8> payload) -> coop::Async<bool>;

// send a to-ds qos-null keepalive frame to the ap; used by link_task to keep
// the association fresh against the ap's inactivity timeout
auto send_keepalive() -> coop::Async<bool>;
} // namespace halow
