// The USB cable, by Web Serial or on an Android phone by WebUSB (usbserial.js): the unit's frames
// on its serial port as SLIP sends them (RFC 1055; FRAMES.md, Over the cable), and a new firmware
// to MCUboot's serial recovery: both programs, image 1 into the first slot and image 2 into the
// second (BM20E.md, The port).

import {serialApi} from './usbserial.js';

// The unit's numbers on USB, the programs' and the loader's alike.
export const USB_VENDOR = 0x1915;
export const USB_PRODUCT = 0x8523;
export const FILTER = {usbVendorId: USB_VENDOR, usbProductId: USB_PRODUCT};

const END = 0xC0;
const ESC = 0xDB;
const ESC_END = 0xDC;
const ESC_ESC = 0xDD;
const FRAME_MAX = 20;

export function slip(frame) {
  const out = [END];
  for (const b of frame) {
    if (b === END) out.push(ESC, ESC_END);
    else if (b === ESC) out.push(ESC, ESC_ESC);
    else out.push(b);
  }
  out.push(END);
  return Uint8Array.from(out);
}

// The bytes as they come, frames of 3 to 20 B handed on as each ends; anything else dropped.
export class Unslip {
  constructor(onFrame) {
    this.onFrame = onFrame;
    this.bytes = [];
    this.escaped = false;
    this.spoilt = false;
  }

  push(chunk) {
    for (let b of chunk) {
      if (b === END) {
        if (!this.spoilt && !this.escaped && this.bytes.length >= 3) {
          this.onFrame(Uint8Array.from(this.bytes));
        }
        this.bytes = [];
        this.escaped = this.spoilt = false;
      } else if (b === ESC) {
        this.escaped = true;
      } else {
        if (this.escaped) b = b === ESC_END ? END : b === ESC_ESC ? ESC : b;
        this.escaped = false;
        if (this.bytes.length < FRAME_MAX) this.bytes.push(b);
        else this.spoilt = true;
      }
    }
  }
}

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

// An open port's bytes, read into take() until the cable goes or stop(), which closes the port.
class Reading {
  constructor(port, take) {
    this.port = port;
    this.reader = null;
    this.stopped = false;
    this.done = this.run(take);
  }

  async run(take) {
    while (this.port.readable && !this.stopped) {
      this.reader = this.port.readable.getReader();
      try {
        for (;;) {
          const {value, done} = await this.reader.read();
          if (done) return;
          take(value);
        }
      } catch {
        // a fault the port may recover from, with a new stream; or the cable gone
      } finally {
        this.reader.releaseLock();
      }
    }
  }

  async stop() {
    this.stopped = true;
    await this.reader?.cancel().catch(() => {});
    await this.done;
    await this.port.close().catch(() => {});
  }
}

// The unit's port, its frames to and from the page. What came before it was opened, which the
// unit's queue may still hold, is dropped for the first 200 ms.
export class Cable {
  constructor(port) {
    this.port = port;
    this.onFrame = () => {};
  }

  async open() {
    await this.port.open({baudRate: 115200});
    let dropping = true;
    const unslip = new Unslip((frame) => this.onFrame(frame));
    this.reading = new Reading(this.port, (bytes) => {
      if (!dropping) unslip.push(bytes);
    });
    this.done = this.reading.done;
    await sleep(200);
    dropping = false;
  }

  async send(frame) {
    const writer = this.port.writable.getWriter();
    try {
      await writer.write(slip(frame));
    } finally {
      writer.releaseLock();
    }
  }

  close() {
    return this.reading.stop();
  }
}

// ---- MCUboot's serial recovery: SMP over the port (boot_serial.c, ncs-v3.4.2) ----

// CRC-16 of CCITT, 0x1021 from 0, as MCUboot checks a packet (crc16_itu_t).
export function crc16(bytes, crc = 0) {
  for (const b of bytes) {
    crc ^= b << 8;
    for (let k = 0; k < 8; k++) {
      crc = (crc & 0x8000 ? crc << 1 ^ 0x1021 : crc << 1) & 0xFFFF;
    }
  }
  return crc;
}

// CBOR, the little the recovery's requests and answers want: maps of text keys, whole numbers,
// byte strings, text, true and false (RFC 8949).
function head(major, n) {
  if (n < 24) return [major << 5 | n];
  if (n < 0x100) return [major << 5 | 24, n];
  if (n < 0x10000) return [major << 5 | 25, n >> 8, n & 255];
  return [major << 5 | 26, n >>> 24, n >>> 16 & 255, n >>> 8 & 255, n & 255];
}

export function cbor(map) {
  const out = head(5, Object.keys(map).length);
  for (const [key, value] of Object.entries(map)) {
    const k = new TextEncoder().encode(key);
    out.push(...head(3, k.length), ...k);
    if (value instanceof Uint8Array) {
      out.push(...head(2, value.length));
      for (const b of value) out.push(b);
    } else {
      out.push(...head(0, value));
    }
  }
  return Uint8Array.from(out);
}

export function uncbor(bytes) {
  let at = 0;
  const number = (info) => {
    if (info < 24) return info;
    const n = [1, 2, 4][info - 24];
    if (!n) throw new Error('the loader answered in a way this page does not read');
    let v = 0;
    for (let k = 0; k < n; k++) v = v * 256 + bytes[at++];
    return v;
  };
  const item = () => {
    const first = bytes[at++];
    const major = first >> 5;
    const info = first & 31;
    if (major === 7) return info === 21 ? true : info === 20 ? false : null;
    const n = number(info);
    if (major === 0) return n;
    if (major === 1) return -1 - n;
    if (major === 2 || major === 3) {
      const b = bytes.subarray(at, at += n);
      return major === 3 ? new TextDecoder().decode(b) : b;
    }
    if (major === 5) {
      const map = {};
      for (let k = 0; k < n; k++) map[item()] = item();
      return map;
    }
    throw new Error('the loader answered in a way this page does not read');
  };
  return item();
}

const OP_WRITE = 2;
const GROUP_DEFAULT = 0;
const GROUP_IMAGE = 1;
const ID_RESET = 5;
const ID_UPLOAD = 1;
const LINE = 124;   // base64 characters in a line: BOOT_SERIAL_FRAME_MTU, a whole number of fours
const CHUNK = 512;  // a program's bytes in a request: the page's own choice, MCUboot takes 1 kB

function base64(bytes) {
  let text = '';
  for (const b of bytes) text += String.fromCharCode(b);
  return btoa(text);
}

function unbase64(text) {
  return Uint8Array.from(atob(text), (c) => c.charCodeAt(0));
}

// A request as the port carries it: its length, the SMP packet and its CRC, in base64 lines, the
// first after 6 9, the others after 4 20.
export function smpLines(op, group, id, seq, body) {
  const packet = new Uint8Array(8 + body.length);
  packet.set([op, 0, body.length >> 8, body.length & 255, group >> 8, group & 255, seq & 255,
    id]);
  packet.set(body, 8);
  const crc = crc16(packet);
  const whole = new Uint8Array(packet.length + 4);
  whole.set([packet.length + 2 >> 8, packet.length + 2 & 255]);
  whole.set(packet, 2);
  whole.set([crc >> 8, crc & 255], packet.length + 2);
  const text = base64(whole);
  const out = [];
  for (let at = 0; at < text.length; at += LINE) {
    out.push(...(at ? [4, 20] : [6, 9]), ...new TextEncoder().encode(text.slice(at, at + LINE)),
      10);
  }
  return Uint8Array.from(out);
}

// The loader's answers, read line after line; each whole packet with its CRC handed on as its
// header and its CBOR body.
export class SmpReader {
  constructor(onPacket) {
    this.onPacket = onPacket;
    this.line = [];
    this.got = [];
  }

  push(chunk) {
    for (const b of chunk) {
      if (b !== 10) {
        this.line.push(b);
        continue;
      }
      const line = this.line;
      this.line = [];
      if (line[0] === 6 && line[1] === 9) this.got = [];
      else if (!(line[0] === 4 && line[1] === 20)) continue;
      try {
        this.got.push(...unbase64(String.fromCharCode(...line.slice(2))));
      } catch {
        this.got = [];
        continue;
      }
      if (this.got.length < 2 || this.got.length < 2 + (this.got[0] << 8 | this.got[1])) continue;
      const whole = Uint8Array.from(this.got);
      this.got = [];
      const packet = whole.subarray(2, whole.length - 2);
      if (crc16(whole.subarray(2)) !== 0 || packet.length < 8) continue;
      this.onPacket({op: packet[0] & 7, group: packet[4] << 8 | packet[5], seq: packet[6],
        id: packet[7], body: uncbor(packet.subarray(8))});
    }
  }
}

// The loader's port, one request at a time.
class Loader {
  constructor(port) {
    this.port = port;
    this.seq = 0;
    this.waiting = null;
  }

  async open() {
    await this.port.open({baudRate: 115200});
    const smp = new SmpReader((p) => {
      if (this.waiting && p.seq === this.waiting.seq) this.waiting.resolve(p.body);
    });
    this.reading = new Reading(this.port, (bytes) => smp.push(bytes));
  }

  async ask(group, id, map, ms) {
    const seq = this.seq++ & 255;
    const answer = new Promise((resolve, reject) => {
      const late = setTimeout(() => reject(new Error('the loader does not answer')), ms);
      this.waiting = {seq, resolve: (body) => {
        clearTimeout(late);
        resolve(body);
      }};
    });
    const writer = this.port.writable.getWriter();
    try {
      await writer.write(smpLines(OP_WRITE, group, id, seq, cbor(map)));
    } finally {
      writer.releaseLock();
    }
    const body = await answer;
    this.waiting = null;
    if (body.rc) throw new Error(`the loader refused it (rc ${body.rc})`);
    return body;
  }

  // A program into its slot, from where the loader says it has it; the first request erases the
  // slot, which takes longer.
  async upload(image, bytes, progress) {
    let off = 0;
    while (off < bytes.length) {
      const map = {image, off, data: bytes.subarray(off, off + CHUNK)};
      if (off === 0) map.len = bytes.length;
      const answer = await this.ask(GROUP_IMAGE, ID_UPLOAD, map, off === 0 ? 30000 : 5000);
      if (typeof answer.off !== 'number' || answer.off <= off) {
        throw new Error('the loader lost the place');
      }
      off = answer.off;
      progress(off / bytes.length);
    }
  }

  async reset() {
    await this.ask(GROUP_DEFAULT, ID_RESET, {}, 5000);
  }

  close() {
    return this.reading.stop();
  }
}

// The loader's port, once the unit restarts into it: a port of the unit's numbers that this page
// may open, looked for within MCUboot's 3 s.
async function loaderPort(ms = 3000) {
  const until = Date.now() + ms;
  while (Date.now() < until) {
    for (const port of await serialApi().getPorts()) {
      const info = port.getInfo();
      if (info.usbVendorId !== USB_VENDOR || info.usbProductId !== USB_PRODUCT) continue;
      try {
        const loader = new Loader(port);
        await loader.open();
        return loader;
      } catch {
        // not there yet, or still the unit's program going
      }
    }
    await sleep(100);
  }
  throw new Error('the loader did not show: try again');
}

// Both programs to the loader, the unit restarted into it beforehand (restart(), which closes the
// unit's port): image 1 into the first slot, image 2 into the second; then the unit restarted.
export async function writeFirmware(restart, first, second, progress) {
  await restart();
  const loader = await loaderPort();
  try {
    await loader.upload(1, first, (part) => progress(part / 2));
    await loader.upload(2, second, (part) => progress(0.5 + part / 2));
    await loader.reset();
  } finally {
    await loader.close();
  }
}
