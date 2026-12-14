# YAPS — the MM8108 host datapath

Everything the host exchanges with the MM8108 firmware after boot — commands,
events, data frames, beacons, TX statuses — travels over YAPS ("yet another
page system"), a pair of memory-mapped byte streams backed by 256-byte pages
inside the chip. There are no ring indices or doorbell registers visible to the
host; the two stream addresses plus a status block are the whole interface.

Reference: MorseMicro/mm-iot-cmsis `morselib/src/driver/morse_driver/mm8108/{yaps.c,yaps-hw.c,yaps-hw.h}`,
`skbq.c`, `skb_header.h`. Everything below is little-endian.

## Discovery

The booted firmware publishes a `YAPS_TABLE` tlv (tag 3) in the extended host
table (see `src/halow/host-table.cpp`). It yields:

| field | EKH05 observed | meaning |
|-------|----------------|---------|
| `ysl_addr` | 0x170000 | from-chip stream ("yaps stream link") |
| `yds_addr` | 0x170000 | to-chip stream ("yaps data stream") |
| `status_regs_addr` | 0x178000 | 18×u32 status block |
| `tc_*_pool_size`, `fc_*_pool_size` | cmd 8, ... | page budget per pool |
| `tc_*_q_size`, `fc_*_q_size` | cmd 4, ... | packet budget per queue |
| `yaps_reserved_page_size` | 256 | added to every delimiter size field |

`ysl_addr` and `yds_addr` may be equal — reads and writes at that address hit
different hardware (stream) ports, not RAM.

## Queues and pools

Four to-chip (tc) queues, selected by the delimiter pool id on write:

| id | queue | fed by skb channels |
|----|-------|---------------------|
| 0 | TX (data) | 0x00 data, 0x01 ndp, 0x02 data-noack, 0xEE loopback |
| 1 | CMD | 0xFE command |
| 2 | BEACON | 0x03 beacon |
| 3 | MGMT | 0x04 mgmt |

Four from-chip (fc) queues, reported in the delimiter pool id on read:
4 = RX (data), 5 = CMD_RESP, 6 = TX_STATUS, 7 = AUX. The fc queues all arrive
interleaved on the single `ysl` stream; the pool id only says which chip-side
pool the pages came from — demux is by skb channel, not pool id.

## Frame format

One frame, written to `yds_addr` with a single CMD53 multi-byte write (this
write alone hands the frame to the firmware — no doorbell):

```
[delimiter u32][morse skb header 40 B][offset pad][payload][tail pad to 4 B]
```

### Delimiter

```
bits  0..13  pkt_size   = frame bytes after the delimiter + reserved_page_size (256)
bits 14..16  pool_id    tc queue (tx) / fc queue (rx)
bits 17..18  padding    bytes of tail pad = (4 - pkt_size%4) % 4
bit  19      irq        raise host irq when consumed (tx); chip sets it freely (rx)
bits 20..24  reserved   0
bits 25..31  crc7       crc7-sd over bits 0..24, computed big-endian bytewise
                        (see delim_crc in src/halow/yaps.cpp)
```

Note `pkt_size` includes `reserved_page_size`, so the useful payload bound per
frame is 0x3fff − 256 bytes; the reference caps RX frames at 1628 B payload and
TX at 16128 B total.

### morse skb header (40 B, `skb_header.h`)

```
off 0  u8  sync       0xAA (0xBB marks a chip-owned buffer, never seen by host)
off 1  u8  channel    see table above; 0xFF = tx status
off 2  u16 len        payload length, excluding this header and padding
off 4  u8  offset     pad bytes between header end and payload start
off 5  u8+u16 checksum  xor-of-u32s check; firmware leaves it 0 unless enabled,
                        host TX always writes 0
off 8  32 B union     tx_info (tx), rx_status (rx), tx_status (channel 0xFF)
```

- `tx_info`: u32 flags (vif id in bits 4..11, key idx 12..14), u32 pkt_id,
  u8 tid, u8 tid_params, u8 mmss_params, u8 pad, then 4× {u32 rate_code,
  u8 count}. All-zero is accepted (no rate control hints).
- `rx_status`: u32 flags, u32 rate_code, u16 rssi, u16 freq_100khz,
  u8 bss_color, i8 noise_dbm, u16 pad, u64 rx_timestamp_us.

## Reading (from-chip)

Poll the u32 at `ysl_addr`: 0 = nothing pending, otherwise it is the delimiter
of the next frame. Validate crc7/padding, then read
`pkt_size − reserved_page_size + padding` bytes from `ysl_addr + 4`. Both the
delimiter read and the payload read pop stream state — the payload must be
consumed in a single multi-byte read of the exact rounded size.

## Flow control — the status block

18 u32 at `status_regs_addr`, read as one chunk:

```
 0..7  free pages per pool: tc tx, tc cmd, tc beacon, tc mgmt,
                            fc rx, fc resp, fc tx_status, fc aux
 8..13 packets queued: tc tx, tc cmd, tc beacon, tc mgmt, fc, fc done
 14    fc rx bytes in queue
 15    tc delimiter crc failure detected (fatal: chip and host now disagree
       on stream position)
 16    fc host ysl status / scratch
 17    lock — firmware is updating the block; re-read while nonzero
```

Before every TX: re-read the block, then require queue space
(`packets queued < q_size`) and page budget. Pages required for a frame =
`ceil((frame_len + reserved_page_size) / 256) + 1 metadata page + 1
phandle-corruption-workaround page` (the extra +1 mirrors the reference
driver's `YAPS_PHANDLE_CORRUPTION_WAR_EXTRA_PAGE`).

The counters are chip-updated; the host may optimistically decrement its
cached copy between reads (the reference does; we just re-read).

## Interrupts

Host irq line bits 0 (`FC_PKT_WAITING`) and 1 (`FC_PACKET_FREED_UP`) of the
INT1 block (`0x3c50` sts / `+8` clr / `+0xc` en) map to YAPS events. Both are
enabled by `init_yaps`; routing them to the physical irq pin additionally
requires the SDIO CCCR interrupt enables (function 0, reg `0x04` = master +
func1) and the continuous-SPI-interrupt bit (reg `0x07` bit 5), set during
`halow::init`. The pin is active low and level-held while any enabled status
bit is set. `rx_task` (command.cpp) sleeps on it via `halow::chip_irq_event`,
acks INT1 and drains/demuxes the from-chip stream; the irq bit is set in
every TX delimiter (the reference sets it on the last frame of a burst, and
every frame here is written alone).
