# AC636N Bluetooth LE baseband

Found from the IR of the SDK's `btctrler.a` (`RF_ble.c`, `ll_slave.c`, `link_layer.c`, `analog.c`) and tested on
the Free3 (ram run, BlueZ central). Code: `src/soc/ac636n/hal/bt-rf.cpp` (radio), `src/soc/ac636n/hal/ble.cpp`
(advertising and one peripheral connection), `apps/ac636n-ble-test` (ll control, l2cap, a small gatt server).
The register names are not known; they are named by offset (`src/soc/ac636n/hw/bt.hpp`). The SDK's names of the
descriptor fields are kept.

## Registers
- `0x1c8000` le baseband control. `+0x1c`/`+0x20`/`+0x24`: the indirect "anchor" registers (below).
  `+0x28` interrupt enable, `+0x2c` clear (write 1), `+0x30` pending: bit `id` the event interrupt (irq 39),
  bit `id + 8` the rx interrupt (irq 38). `+0x38` bit 1: busy (wait for 0 after stopping the anchor counter).
- `0x1cfc84` / `0x1cfcbc`: start / end of the exchange memory (ram). The hardware addresses it with 16-bit offsets.
  `+0` holds a u16 per hardware instance: `descriptor offset | 0x8000`.

## Anchor registers
Write: `[0x20] = value; [0x1c] = idx << 10 | id << 4 | 5`. Read: `[0x1c] = idx << 10 | id << 4 | 2; [0x24]`.
Each access separated by `csync` (as the sdk): without it a read returns the value of the previous read.
| idx | meaning |
|---|---|
| 0, 14 | anchor counter low / high (`0x8000` in 14 = run) |
| 1, 15 | interval in 625 us slots, low / high (`0x8000` in 15 = event enable) |
| 2 | `state << 12 | latency_en << 11 | latency` (state 2 advertising, 7 slave, 6 master, 1 scan, 3 initiating) |
| 3 | connection event counter: in the event interrupt, the counter of the next event (the one that ended + 1) |
| 4 | window offset of the next anchor in slots, `| 0x8000` (connection start and update) |
| 5 | instant of a connection update (the hardware applies 1, 4, 2 there) |
| 6 | channels: advertising `0x4000 | hop << 8 | ...`, connection `0x8000 | hop << 8 | last unmapped channel` (csa #1; written as `hop` at the start, the hardware advances it) |
| 7 | 0 before starting |
| 8 | random advertising delay (`0xc000` on, 0 off) |
| 10 | bit 6: channel selection algorithm #2 |

## Descriptor (`ble_param`, 0x144 bytes)
- `TXPTRn`/`RXPTRn`: exchange memory offsets of two tx and two rx buffers (ping-pong), the data 4-byte aligned.
- tx: `TXAHDRn` advertising header (type, TxAdd bit 4, RxAdd bit 5), 0 for data pdus.
  `TXDHDRn` = `length << 8 | md << 3 | sn << 2 | llid`. `TXTOG` bit 0: the buffer sent next.
- rx: `RXAHDRn` (type bits 0-3, ChSel 5, TxAdd 6, RxAdd 7), `RXDHDRn` = `length << 8 | md << 4 | sn << 3 |
  nesn << 2 | llid`, `RXSTATn` bits 0-3 = 1 for a good pdu (bit 3 set on bad ones), bit 8 = it acknowledged ours.
  `RXTOG` bit 0: the buffer filled next. `EVTCOUNT`: the counter of the current connection event.
- `BDADDR0/1` access address, `CRCWORD0/1` crc init, `LOCALADR*` own address (with `FORMAT |= 8`,
  `OPTCNTL` bit 4 clear = match it), `FILTERCNTL` bits 3/4 scan / connect filter.
- `WINCNTL0/1` receive window (us) of the next anchor, `WINCNTL2`, `WIDEN0` = widening / 625,
  `WIDEN1` = widening % 625 | 0x5000.
- `FRQ_IDX0/FRQ_TBL0[40]`: channel index and MHz above 2402 for all channels, `FRQ_IDX1/FRQ_TBL1`: the used data
  channels packed (the remapping table), `CHMAP0-2` the map and the count of used channels (`CHMAP2` bits 5+).

## Advertising (ADV_IND)
Two tx buffers: `[TXTOG]` the advertisement, the other one SCAN_RSP. The hardware answers SCAN_REQ itself.
`ADVIDX = channels << 14 | pdu spacing in us` (1250 for ADV_IND). The event interrupt after each advertising
event refills both buffers. A received pdu is in rx buffer `RXTOG ^ 1`; a CONNECT_IND for the local address
must start the connection in the rx interrupt (the transmit window starts 1.25 ms after it).

## Starting a connection as the slave (`le_hw_ioctrl(6)`)
In order: priority 28; `ANCHOR = 0x8000`, `TXTOG &= ~2`, `RXTOG = 0`; access address and crc init;
`OPTCNTL |= 4`, `&= ~0x200`, `|= 0xc00`, `|= 0x1000`; `INTFRAME = INTFRAME & ~0x30 | 0x10`;
`TXBUFnCNTL |= 1`; `ANCHOR = ANCHOR & 0x8000 | 4` (1M phy); anchor 5 = 0; anchor 4 = `winoffset * 2 - 1 | 0x8000`
(0 if the offset is 0); state 7; widening; anchor 8 = 0; anchor 3 = 0, `EVTCOUNT = 0`;
`WINCNTL = winsize * 1250 + 1250`, `WINCNTL2 = 50`; interval; channel map; anchor 6 = hop;
`TXAHDRn = 0`, `TXDHDR[TXTOG] = 1` (empty, sn 0), the other `5`.
- widening = `2 * (interval_us * (master sca ppm + 500) * (latency + 1) / 1e6) + 2` us.
- after the first good pdu (and after each update) the window becomes `2 * widening + 50`.

## Data pdus
- tx: `TXBUFnCNTL` bit 0 = 1 means free (the central acknowledged it, or nothing loaded: an empty pdu is sent).
  Loading: copy the payload, `TXPTRn`, `TXAHDRn = 0`, `TXDHDRn` (keep bit 2, the sn of that buffer),
  `INTFRAME` bit 6 = md, then clear `TXBUFnCNTL` bit 0. Buffer `TXTOG` first.
- rx: in the rx interrupt, `RXBUFnCNTL` bit 0 = 1 means filled. Buffer `RXTOG` first (the older one if both),
  clear bit 0 to give it back. The hardware handles sn / nesn and retransmissions.
- the event interrupt (irq 39) comes about 0.2 ms after the end of each connection event.

## Connection update and channel map update
On LL_CONNECTION_UPDATE_IND: anchor 5 = instant. In the event interrupt of the event before the instant
(anchor 3 = instant - 1): `WINCNTL = winsize * 1250 + 625 (+ a widening offset)`, state 7 again, the new
widening (at most 500 us), anchor 4 = `winoffset * 2 - 1 | 0x8000`, the new interval. The hardware moves the anchor
at the instant. LL_CHANNEL_MAP_IND: the new map is written in the same event interrupt.
Both are taken from the rx interrupt (and queued for the host's log only): handled by the task, they were
lost when it was held up (the p-256 key pair of a pairing request, then 535 ms in one piece, let BlueZ's early
update's instant pass, `Lost::instant`).

The hardware reads the descriptor's map and tables at every event: a local change of the map takes effect
at the next event without any anchor write. For a remapped event it tunes to `FRQ_TBL1[unmapped % used count]`
(`CHMAP2` bits 5+) and reports `FRQ_IDX1` of the same index in `LASTCHMAP`; `FRQ_TBL0` and the `FRQ_TBL1`
entries past the count are not used.

Missed events after a LL_CHANNEL_MAP_IND (session 014) are the master's: with the BlueZ host's controller
(ASUS 0b05:185c) the master, for a whole map period and differently from run to run, stays on the previous map
(transmits on the unmapped channel), or remaps with the new map but the previous used channel count, or is
right. Found by setting every `FRQ_TBL0` / `FRQ_TBL1` entry to one candidate frequency for a remapped event
(the radio's own choice then does not matter) and seeing which candidate receives. With another host
(MediaTek 0489:e0cd, BlueZ 5.86, its own afh: 17 map changes in 30 s) the remapped events are received as the
others (4 missed of ~520) and the master is always on the csa #1 channel of the new map.

## Host
The link layer's control procedures, l2cap and the gatt server are SoC independent in `src/ble/host.cpp`
(`ble::host`: an attribute table from the app, notify, the connection parameter request, terminate) on the
controller boundary `src/ble/link.hpp`, which `hal/ble.cpp` implements. Log lines with `CONFIG_BLE_LOG`.

## Encryption and pairing
- The baseband does not encrypt: the sdk runs aes-ccm over each data pdu in software around the AES block
  (`ble_hw_encrpty` / `ble_hw_decrypt`, `ccm_memory_v2` at 0x1e4300) and the hardware sends the bytes as given.
  Here `src/ble/sec.cpp` does it with `crypto::Aes128`: the driver encrypts a pdu when it is queued (task) and
  decrypts in the rx interrupt (a failed mic ends the connection silently, `Lost::mic`: the host sees a
  supervision timeout; a bad mic of ours makes the host end it with 0x3d; both seen with a bit flipped on
  purpose). Nonce: the 39-bit packet counter
  lsb first, bit 39 set for central to peripheral, then iv = ivm | ivs (lsb first); the additional data is the
  header's llid; mic 4 bytes. sk = e(ltk, skds | skdm) with the spec's msb-first notation. Checked against the
  core 6.C sample data (sk 99ad1b52..., LL_START_ENC_RSP 9fcda7f448 / a34c13a415). `RXSTAT` other than 1
  (retransmissions, crc errors) gives an empty pdu, so each decrypted pdu takes one counter value.
- `ble::host`: LL_ENC_REQ -> LL_ENC_RSP (random skds, ivs), the ltk (the running pairing's, or the app's
  `get_ltk`), LL_START_ENC_REQ and decryption on (the central sends only empty pdus until its encrypted
  LL_START_ENC_RSP), then encryption on and our LL_START_ENC_RSP; l2cap data is held meanwhile. Pause is
  answered (seen: BlueZ's HCI_LE_Start_Encryption on an encrypted link, key refresh complete, reads after
  it). Without a key LL_REJECT_IND (pin or key missing). Attributes with `Attr::Secure` answer insufficient
  authentication on a plain link (BlueZ then pairs or encrypts). Att mtu up to 247 (BlueZ asks for 517,
  gets 247; l2cap frames in 27-byte pdus, sent only when all of them fit the link's 16-entry queue), 128-bit
  uuids, Stream attributes (writes of any length to a callback: the vendor protocol), read blob.
- `src/ble/smp.cpp`: le secure connections, just works, as the responder; legacy pairing is refused. f4 / f5 / f6
  checked against the core 3.H appendix d vectors (tests/ble-sec.cpp). The central's identity (irk, address) is
  taken when distributed.
- P-256 (`src/crypto/p256`, 48 MHz, flashed firmware): the key pair 47-50 ms (a comb on a table of the
  generator), the dhkey 106 ms (4-bit windows); before: 534 ms each (double-and-add-always, a generic montgomery
  field at -Oz). Most of it is -O2 for the field (`p256-field.cpp`, 3x; the cpu runs ~1.6 cycles per instruction,
  a field multiplication is 22.5 us), the rest the comb / windows. Both run in slices (`p256::Mul::step()`, at most
  11 ms) from `host::poll()` while `host::busy()`, the task yields between them: the key pair of the next pairing
  ahead of it (after `init()` and after each pairing, one use each), the dhkey after our public key and confirm
  are out (needed at the central's dhkey check; finished on the spot if it comes earlier).
- Random numbers (`hal/rng.cpp`): HMAC_DRBG (sha-256, `src/crypto/hmac-drbg`) seeded at `rng::init()` with
  512 single conversions each of the band gap and vbat (~0.3 s; 2-3 codes of noise, 0.4-0.8 bits of
  min-entropy each, no correlation with the previous one) hashed with sha-256. The sdk's `get_random_number`
  reads `RAND64L` (0x1e3b00), which is no random source: a 32-bit galois lfsr with the crc-32 polynomial
  0x04c11db7 (shift left), one step per read and ~284 kHz; `RAND64H` holds the bits shifted out of it.
  Its state shows in the pairing's nonces, from which the private key generated just before would follow.
- Slots (`CONFIG_KB_BLE_SLOTS`): free3 3 by the slide switch, named `Free3-A..C`; free2 1, named `Free2` (no
  suffix with one slot). Address of slot n: the btif address with its top byte xor (n + 1) << 4 (free2:
  7a:7b:bc:d2:90:97, as hanlinyue-freex).
- Bonds: one per slot in the ble store (`apps/keyboard/ble-store.cpp`), a new pairing replaces it.
  The keyboard (`apps/keyboard/bt.cpp`) accepts a pairing only while the slot has no bond or in the pairing
  mode (smp answers pairing not supported, BlueZ then disconnects) and sends the security request after
  connecting.
- Seen with BlueZ (ASUS host): `pair` -> bonded, encrypted; a reconnect and a fresh boot encrypt with the
  stored ltk; a secure attribute read makes BlueZ pair on its own (its agent asks to accept).

## Slave latency
`le_hw_ioctrl` sets anchor 2 `latency_en << 11 | latency` (latency_en = latency != 0) at the connection start
and at an update. With bit 11 set the hardware skips up to `latency` events by itself: no event interrupt for
a skipped event, anchor 3 then jumps by latency + 1 (seen: every 5th event at latency 4). Anchor 9 bits 7+
read the latency count (`__get_latency_cnt`), `__set_latency_enable` also sets anchor 9 bit 6. The sdk's event
interrupt keeps a hold count of events that must be listened to and clears bit 11 while it is not 0
(`__set_latency_disable`), else sets it: hold 1 while a pdu is queued or unacknowledged, or when the event had
no good pdu acknowledging ours (`RXSTAT` bit 8); hold 3 after a received data pdu (not ll control); hold 2 and
bit 11 cleared at once when a pdu is sent (`ble_latency_manualhold`). Here also hold 1 while an update or a
map change is pending, so the event before the instant is there to apply it (seen: every event from the
LL_CHANNEL_MAP_IND to the instant, the latency resumed after).

## Receive window after missed events
`ble_window_autozoom` (sdk event interrupt, `config_vendor_le_bb` 0): each listened event without any pdu
moves the next anchor 100 us earlier and widens the window of its first packet by 200 us (up to a widening
of 2 ms), `__hw_set_widen_drift`: anchor 16 = whole slots, anchor 7 = the bit offset (12-bit signed, `| 0x8000`),
`WINCNTL0/1` = the window; the bit offset is relative to `625 - (0x1c800c & 0x3ff) - (0x1c8014 & 0xff)`.
The next pdu (good or bad) puts the normal window (2 widenings + 50 us) back; the hardware resyncs the anchor.
Not applied while the window is still the transmit window (connection start, update).

## Radio (`bt-rf.cpp`)
- crystal load capacitors: WLA_CON8 bits 11-14 / 15-18, the sdk sets 10 / 10 (`clk_init_osc_cap`), the rom
  leaves 3 / 3 (`CONFIG_AC636N_OSC_CAP`).
- trims (`set_bt_trim_mode`, `bt_ldo_trim`, measured once and kept, the sdk's vm item 93 in the same 27-byte
  layout): tx dc (mdm 0x08), tx iq (mdm 0x10), rx dc steps (WLA_CON1), rx iq (mdm 0x14) from the modem's
  loopback measures; the ldo levels from the adc (bt mux: WLA_CON4 bit 6, the ldo selected by WLA_CON0
  bits 11-13), so the band gap trim of the adc must be known. The Free3: freex's stored values
  tx dc -6 -5, iq 120 120 6, rx dc 1 1, iq 121 -2, ldo 4 5 4 2 4 4 1 5; measured here (band gap +5 steps)
  tx dc -6 -6, iq 120 120 7, rx dc 1 1, iq 119 -3, ldo 4 5 5 2 4 4 1 5. About 370 ms.
- the trims are kept in the ble store (`apps/keyboard/ble-store.cpp`, a freex::Store in
  `CONFIG_KB_BLE_SECTOR_A` / `B`, the Free3: 0x79000 / 0x7a000) with the band gap trim and the flash's unique id
  of their measure; used when both match (the ram run, band gap trim not known: any band gap trim), measured and
  stored otherwise (not stored without a band gap trim). The sdk takes its item 93 whenever it is there and does
  not check `ldo_en`. Rf init 572 ms measuring, 203 ms with stored trims. The ldo levels need the right band
  gap trim: with +4 steps instead of +5 two ldos were a step higher. With +5, ldo 2 is 4 or 5 from run to run.
- reception measured on the Free3 (15 ms interval, ~1700 events): the crc errors gather on the data channels
  in the host's 2.4 GHz wi-fi (2447 MHz, -29 dBm); restricted by the host's channel classification to 0-14:
  3 errors in 1720 pdus.
