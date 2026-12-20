// The cable's side of the page (../cable.js): the frames' SLIP, and the loader's requests as
// MCUboot reads them (boot_serial.c): lines of at most 127 B, the length, the CRC, the CBOR.
import assert from 'node:assert/strict';
import {test} from 'node:test';

import {
  SmpReader, Unslip, cbor, crc16, slip, smpLines, uncbor, writeFirmware,
} from '../cable.js';

test('a frame goes as SLIP sends it and comes back whole', () => {
  const frame = Uint8Array.of(1, 0xC0, 2, 0xDB, 3);
  const sent = slip(frame);
  assert.deepEqual([...sent], [0xC0, 1, 0xDB, 0xDC, 2, 0xDB, 0xDD, 3, 0xC0]);
  const got = [];
  const unslip = new Unslip((f) => got.push([...f]));
  unslip.push(Uint8Array.of(7, 7));               // the rest of a frame cut off: dropped
  unslip.push(sent.subarray(0, 4));
  unslip.push(sent.subarray(4));
  unslip.push(slip(new Uint8Array(21)));           // longer than a frame: dropped
  unslip.push(slip(Uint8Array.of(1, 2)));          // shorter than a frame: dropped
  assert.deepEqual(got, [[...frame]]);
});

test('the CRC is CCITT\'s from 0, as MCUboot checks it', () => {
  assert.equal(crc16(new TextEncoder().encode('123456789')), 0x31C3);  // CRC-16/XMODEM's check
});

test('CBOR there and back', () => {
  const data = Uint8Array.from({length: 300}, (_, k) => k & 255);
  const bytes = cbor({image: 2, len: 70000, off: 512, data});
  assert.deepEqual([...bytes.subarray(0, 7)], [0xA4, 0x65, ...new TextEncoder().encode('image')]);
  const back = uncbor(bytes);
  assert.equal(back.image, 2);
  assert.equal(back.len, 70000);
  assert.equal(back.off, 512);
  assert.deepEqual([...back.data], [...data]);
  assert.deepEqual(uncbor(Uint8Array.of(0xA2, 0x62, 0x72, 0x63, 0x20, 0x63, 0x6F, 0x66, 0x66,
    0x19, 0x02, 0x00)), {rc: -1, off: 512});
});

test('a request in lines the loader reads, each decoded alone', () => {
  const data = Uint8Array.from({length: 512}, (_, k) => k * 7 & 255);
  const body = cbor({image: 1, off: 0, data, len: 4096});
  const lines = smpLines(2, 1, 1, 9, body);
  let at = 0;
  let first = true;
  const decoded = [];
  while (at < lines.length) {
    const end = lines.indexOf(10, at);
    const line = lines.subarray(at, end + 1);
    assert.ok(line.length <= 127);
    assert.deepEqual([...line.subarray(0, 2)], first ? [6, 9] : [4, 20]);
    decoded.push(...Buffer.from(Buffer.from(line.subarray(2, -1)).toString(), 'base64'));
    first = false;
    at = end + 1;
  }
  const whole = Uint8Array.from(decoded);
  assert.equal(whole[0] << 8 | whole[1], whole.length - 2);
  assert.equal(crc16(whole.subarray(2)), 0);
  assert.deepEqual([...whole.subarray(2, 10)], [2, 0, body.length >> 8, body.length & 255, 0, 1, 9,
    1]);
  const packets = [];
  new SmpReader((p) => packets.push(p)).push(lines);
  assert.equal(packets.length, 1);
  assert.deepEqual([packets[0].op, packets[0].group, packets[0].seq, packets[0].id], [2, 1, 9, 1]);
  assert.equal(packets[0].body.len, 4096);
  assert.deepEqual([...packets[0].body.data], [...data]);
});

// MCUboot's recovery stood in for, on a port as Web Serial gives it: the slots kept, each request
// answered as boot_serial.c answers, the op one up, in lines of its own.
function loader() {
  const slots = {1: [], 2: []};
  const seen = {reset: false};
  let into;
  const port = {
    readable: null,
    writable: null,
    getInfo: () => ({usbVendorId: 0x1915, usbProductId: 0x8523}),
    async open() {
      port.readable = new ReadableStream({start: (c) => { into = c; }, cancel: () => {}});
      const smp = new SmpReader((p) => {
        let answer = {rc: 0};
        if (p.group === 1 && p.id === 1) {
          const {image, off, data} = p.body;
          if (off === 0) slots[image] = [];
          slots[image].push(...data);
          answer = {rc: 0, off: off + data.length};
        } else if (p.group === 0 && p.id === 5) {
          seen.reset = true;
        }
        into.enqueue(smpLines(p.op + 1, p.group, p.id, p.seq, cbor(answer)));
      });
      port.writable = new WritableStream({write: (chunk) => smp.push(chunk)});
    },
    async close() {},
  };
  return {port, slots, seen};
}

test('both programs to the loader, each into its slot, then the restart', async () => {
  const {port, slots, seen} = loader();
  Object.defineProperty(globalThis.navigator, 'serial',
    {value: {getPorts: async () => [port]}, configurable: true});
  const first = Uint8Array.from({length: 1500}, (_, k) => k & 255);
  const second = Uint8Array.from({length: 700}, (_, k) => 255 - (k & 255));
  let restarted = false;
  let last = 0;
  await writeFirmware(async () => { restarted = true; }, first, second, (part) => { last = part; });
  assert.ok(restarted && seen.reset);
  assert.equal(last, 1);
  assert.deepEqual(slots[1], [...first]);
  assert.deepEqual(slots[2], [...second]);
});
