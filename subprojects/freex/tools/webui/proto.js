// The configuration protocol (src/freex/proto.hpp) over Web Serial (USB CDC), as tools/fxctl.py.
// Frame: u16 length | u8 command | u8 seq | payload | u16 CRC-16/CCITT-FALSE (little endian); response
// payload: u8 status | data.
'use strict';

const FxProto = (() => {
  const VID = 0x4c4a, PID = 0x4658;
  const CMD = {info: 1, configRead: 7, configWrite: 8, configCommit: 9, configReset: 10, ble: 11, led: 12,
               profile: 13, body: 15};
  const STATUS = {0: 'ok', 1: 'bad frame', 2: 'bad crc', 3: 'unknown command', 4: 'bad parameter',
                  5: 'bad config', 6: 'busy', 7: 'storage error', 8: 'unsupported'};
  const BAD_CONFIG = 5;
  const MODELS = {1: 'Free3', 2: 'Free2'};
  const CHARGE = ['none', 'charging', 'full'];
  const CHUNK = 256;

  function crc16(bytes, crc = 0xffff) {
    for (const b of bytes) {
      crc ^= b << 8;
      for (let i = 0; i < 8; i++) crc = crc & 0x8000 ? ((crc << 1) ^ 0x1021) & 0xffff : (crc << 1) & 0xffff;
    }
    return crc;
  }

  class ProtoError extends Error {
    constructor(message, status, data) {
      super(message);
      this.status = status;
      this.data = data;
    }
  }

  const u16 = (d, o) => d[o] | d[o + 1] << 8;
  const u32 = (d, o) => (d[o] | d[o + 1] << 8 | d[o + 2] << 16 | d[o + 3] << 24) >>> 0;
  const le16 = v => [v & 0xff, v >> 8 & 0xff];

  class Link {
    constructor(port) {
      this.port = port;
      this.seq = 0;
      this.buf = [];
      this.waiter = null;
      this.queue = Promise.resolve();
      this.closed = false;
    }

    async open() {
      await this.port.open({baudRate: 115200});
      this.writer = this.port.writable.getWriter();
      this.reading = this.readLoop();
    }

    async readLoop() {
      try {
        this.reader = this.port.readable.getReader();
        for (;;) {
          const {value, done} = await this.reader.read();
          if (done) break;
          for (const b of value) this.buf.push(b);
          if (this.waiter) this.waiter();
        }
      } catch (e) {
        // the device went away (or close())
      } finally {
        this.closed = true;
        if (this.waiter) this.waiter();
      }
    }

    async close() {
      this.closed = true;
      try { await this.reader?.cancel(); } catch {}
      try { this.reader?.releaseLock(); } catch {}
      try { this.writer?.releaseLock(); } catch {}
      try { await this.port.close(); } catch {}
    }

    // one request at a time (the poll and the user's actions share the port)
    request(command, payload = [], timeout = 2000) {
      const run = () => this.exchange(command, payload, timeout);
      const p = this.queue.then(run, run);
      this.queue = p.catch(() => {});
      return p;
    }

    async exchange(command, payload, timeout) {
      if (this.closed) throw new ProtoError('not connected');
      this.seq = (this.seq + 1) & 0xff || 1;
      const body = [...le16(2 + payload.length), command, this.seq, ...payload];
      this.buf = [];
      await this.writer.write(new Uint8Array([...body, ...le16(crc16(body))]));
      const end = performance.now() + timeout;
      for (;;) {
        if (this.buf.length >= 2) {
          const n = u16(this.buf, 0);
          if (this.buf.length >= n + 4) {
            const f = this.buf.splice(0, n + 4);
            if (crc16(f.slice(0, -2)) !== u16(f, n + 2)) throw new ProtoError('response CRC mismatch');
            if (f[2] !== command || f[3] !== this.seq) throw new ProtoError('unexpected response');
            return {status: f[4], data: new Uint8Array(f.slice(5, -2))};
          }
        }
        if (this.closed) throw new ProtoError('not connected');
        const left = end - performance.now();
        if (left <= 0) throw new ProtoError('no response (timeout)');
        await new Promise(r => {
          const t = setTimeout(r, left);
          this.waiter = () => { clearTimeout(t); r(); };
        });
        this.waiter = null;
      }
    }

    async ok(command, payload = [], timeout = 2000) {
      const r = await this.request(command, payload, timeout);
      if (r.status !== 0) throw new ProtoError(`error: ${STATUS[r.status] || r.status}`, r.status, r.data);
      return r.data;
    }

    // info record (fxctl.py show_info)
    async info() {
      const d = await this.ok(CMD.info);
      const ver = d[0];
      const out = {model: MODELS[d[1]] || `model ${d[1]}`, modelId: d[1], fw: u16(d, 2), uptime: u32(d, 4),
                   battery_mv: u16(d, 18)};
      let o = 32;
      if (ver >= 2) {
        out.charge = CHARGE[d[o]] || 'none';
        out.usb_power = !!(d[o + 1] & 1);
        out.rest = !!(d[o + 1] & 8);
        out.keys_down = d[o + 2];
        o += 4;
      }
      if (ver >= 3) {
        out.profile = d[o];
        out.source = d[o + 1] === 1 ? 'stored' : 'built-in';
        out.blob_version = u16(d, o + 2);
        o += 10;
      }
      if (ver >= 4) o += 12;
      out.build = new TextDecoder().decode(d.subarray(o)).split('\0')[0];
      out.keys = out.modelId === 2 ? 2 : 3;
      return out;
    }

    async configRead() {
      const blob = [];
      let total = null;
      while (total === null || blob.length < total) {
        const d = await this.ok(CMD.configRead, [...le16(blob.length), ...le16(CHUNK)]);
        total = u16(d, 0);
        if (d.length === 2) break;
        blob.push(...d.subarray(2));
      }
      if (blob.length !== total) throw new ProtoError(`read ${blob.length} of ${total} bytes`);
      return new Uint8Array(blob);
    }

    // staging, then commit (validated by the firmware; rejected: ProtoError with .reject = {error, offset})
    async configWrite(blob, progress = () => {}) {
      for (let off = 0; off < blob.length; off += CHUNK) {
        progress(off / blob.length);
        await this.ok(CMD.configWrite, [...le16(off), ...blob.subarray(off, off + CHUNK)]);
      }
      progress(1);
      const r = await this.request(CMD.configCommit, le16(blob.length), 5000);
      if (r.status === BAD_CONFIG && r.data.length === 3) {
        const e = new ProtoError('config rejected', r.status, r.data);
        e.reject = {error: r.data[0], offset: u16(r.data, 1)};
        throw e;
      }
      if (r.status !== 0) throw new ProtoError(`error: ${STATUS[r.status] || r.status}`, r.status);
      return u32(r.data, 0);
    }

    configReset() {
      return this.ok(CMD.configReset, [], 5000);
    }

    // profiles: {host, profile} (the current host slot's profile); set: 0..3
    async profile(set) {
      const d = await this.ok(CMD.profile, set === undefined ? [] : [set]);
      return {host: d[0], profile: d[1]};
    }

    // brightness: {b, k} (LED status, op 0)
    async brightness() {
      const d = await this.ok(CMD.led, [0]);
      return {b: d.length > 7 ? d[7] : null, k: d.length > 8 ? d[8] : null};
    }

    // battery % as the firmware computes it (BLE status, op 0: read only)
    async batteryPct() {
      const d = await this.ok(CMD.ble, [0]);
      return d.length > 19 ? d[19] : null;
    }

    // body colour id (0 = not set); set: 1..7
    async body(set) {
      const d = await this.ok(CMD.body, set === undefined ? [] : [set]);
      return d[0];
    }
  }

  return {VID, PID, CMD, STATUS, MODELS, crc16, Link, ProtoError};
})();

if (typeof module !== 'undefined') module.exports = FxProto;
