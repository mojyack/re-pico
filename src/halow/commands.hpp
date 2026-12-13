#pragma once
#include <noxx/int.hpp>

#include "dot11.hpp"

// firmware command interface (ref common/morse_commands.h, semver 57.0.0).
// request structs cover the payload after the command header; response
// structs cover the payload after the header and status word (see
// send_command in command.hpp). commands without a payload have no struct.
namespace halow {
// command ids (enum morse_cmd_id)
struct CommandId {
    enum : u16 {
        SetChannel      = 0x0001,
        GetVersion      = 0x0002,
        SetTxPower      = 0x0003,
        AddInterface    = 0x0004,
        RemoveInterface = 0x0005,
        BssConfig       = 0x0006,
        InstallKey      = 0x000A,
        SetQosParams    = 0x0011,
        SetStaState     = 0x0014,
        ConfigPs        = 0x0016,
        HwScan          = 0x0044,
    };
};

// event ids, arriving unsolicited on the command channel (MORSE_CMD_ID_EVT_*)
struct EventId {
    enum : u16 {
        BeaconLoss     = 0x4002,
        HwScanDone     = 0x4011,
        ConnectionLoss = 0x4013,
    };
};

// header flags field (MORSE_CMD_TYPE_*)
struct CommandFlag {
    enum : u16 {
        Req   = 1 << 0,
        Resp  = 1 << 1,
        Event = 1 << 2,
    };
};

// every command, response and event starts with this (struct morse_cmd_header)
struct CommandHeader {
    u16 flags; // CommandFlag
    u16 message_id;
    u16 len; // payload bytes after this header
    u16 host_id;
    u16 vif_id;
    u16 pad;
} __attribute__((packed));
static_assert(sizeof(CommandHeader) == 12);

// responses carry a status word before their payload (struct morse_cmd_resp)
struct CommandResponse {
    CommandHeader header;
    u32           status;
    u8            data[];
} __attribute__((packed));

// SET_CHANNEL

// enum morse_cmd_dot11_proto_mode
struct Dot11ProtoMode {
    enum : u8 {
        Ah = 0,
    };
};

// struct morse_cmd_req_set_channel
struct SetChannelReq {
    u32 op_chan_freq_hz;
    u8  op_bw_mhz;
    u8  pri_bw_mhz;
    u8  pri_1mhz_chan_idx;
    u8  dot11_mode; // Dot11ProtoMode
    u8  deprecated_reg_tx_power_set;
    u8  is_off_channel;
} __attribute__((packed));
static_assert(sizeof(SetChannelReq) == 10);

// SET_TXPOWER

// struct morse_cmd_req_set_txpower
struct SetTxPowerReq {
    i32 power_qdbm;
} __attribute__((packed));

// ADD_INTERFACE

// enum morse_cmd_interface_type
struct InterfaceType {
    enum : u32 {
        Sta = 1,
    };
};

// struct morse_cmd_req_add_interface
struct AddInterfaceReq {
    net::MacAddr addr;
    u32          interface_type; // InterfaceType
} __attribute__((packed));
static_assert(sizeof(AddInterfaceReq) == 10);

// BSS_CONFIG

// struct morse_cmd_req_bss_config
struct BssConfigReq {
    u16 beacon_interval_tu;
    u16 dtim_period;
    u8  padding[2];
    u32 cssid;
} __attribute__((packed));

// SET_QOS_PARAMS

// struct morse_cmd_req_set_qos_params
struct SetQosParamsReq {
    u8  uapsd;
    u8  queue_idx;
    u8  aifs_slot_count;
    u16 contention_window_min;
    u16 contention_window_max;
    u32 max_txop_usec;
} __attribute__((packed));

// SET_STA_STATE

// enum morse_cmd_ieee80211_sta_state
struct StaState {
    enum : u16 {
        None          = 1,
        Authenticated = 2,
        Authorized    = 4,
    };
};

// struct morse_cmd_req_set_sta_state
struct SetStaStateReq {
    net::MacAddr sta_addr;
    u16          aid;
    u16          state; // StaState
    u8           uapsd_queues;
    u32          flags;
} __attribute__((packed));
static_assert(sizeof(SetStaStateReq) == 15);

// CONFIG_PS

// struct morse_cmd_req_config_ps
struct ConfigPsReq {
    u8 enabled;
    u8 dynamic_ps_offload;
} __attribute__((packed));

// INSTALL_KEY

constexpr auto max_key_len = usize(32); // MORSE_CMD_MAX_KEY_LEN

// enum morse_cmd_key_cipher
struct KeyCipher {
    enum : u8 {
        AesCcm = 1,
    };
};

// enum morse_cmd_aes_key_len
struct AesKeyLen {
    enum : u8 {
        Bits128 = 1,
        Bits256 = 2,
    };
};

// enum morse_cmd_temporal_key_type
struct KeyType {
    enum : u8 {
        Gtk = 1,
        Ptk = 2,
    };
};

// struct morse_cmd_req_install_key
struct InstallKeyReq {
    u64 pn;
    u32 aid;
    u8  key_idx;
    u8  cipher;     // KeyCipher
    u8  key_length; // AesKeyLen
    u8  key_type;   // KeyType
    u8  padding[2];
    u8  key[max_key_len];
} __attribute__((packed));

// HW_SCAN

// MORSE_CMD_HW_SCAN_FLAGS_*
struct HwScanFlag {
    enum : u32 {
        Start = 1 << 0,
        Abort = 1 << 1,
    };
};

// enum morse_cmd_hw_scan_tlv_tag
struct HwScanTlvTag {
    enum : u16 {
        ProbeReq  = 1,
        ChanList  = 2,
        PowerList = 3,
    };
};

// struct morse_cmd_hw_scan_tlv; the value follows
struct HwScanTlvHeader {
    u16 tag; // HwScanTlvTag
    u16 len;
} __attribute__((packed));

// struct morse_cmd_req_hw_scan; tlvs follow
struct HwScanReq {
    u32 flags; // HwScanFlag
    u32 dwell_time_ms;
} __attribute__((packed));
} // namespace halow
