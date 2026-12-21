// The cable's port on an Android phone (../usbserial.js): a stand-in WebUSB device with the unit's
// CDC ACM interfaces, driven as a Web Serial port, and the frames over it as over Web Serial.
import assert from 'node:assert/strict';
import {test} from 'node:test';

import {Cable, FILTER, slip} from '../cable.js';
import {serialApi} from '../usbserial.js';

const ANDROID = 'Mozilla/5.0 (Linux; Android 15; Pixel 8) Chrome/143.0 Mobile Safari/537.36';
const LINUX = 'Mozilla/5.0 (X11; Linux x86_64) Chrome/143.0 Safari/537.36';

// The unit's device as WebUSB shows it: the control interface 0, the data interface 1.
class Device {
  constructor() {
    this.vendorId = 0x1915;
    this.productId = 0x8523;
    this.opened = false;
    this.configuration = null;
    this.configurations = [{interfaces: [
      {interfaceNumber: 0, alternates: [{interfaceClass: 2,
        endpoints: [{direction: 'in', endpointNumber: 3, packetSize: 16}]}]},
      {interfaceNumber: 1, alternates: [{interfaceClass: 10, endpoints: [
        {direction: 'in', endpointNumber: 1, packetSize: 64},
        {direction: 'out', endpointNumber: 2, packetSize: 64}]}]},
    ]}];
    this.log = [];
    this.sent = [];
    this.queue = [];
    this.waiting = null;
  }

  async open() { this.opened = true; this.log.push('open'); }
  async selectConfiguration(n) {
    this.configuration = this.configurations[0];
    this.log.push(`c${n}`);
  }
  async claimInterface(n) { this.log.push(`claim ${n}`); }

  async controlTransferOut(setup, data) {
    const bytes = data ? [...new Uint8Array(data)].join(',') : '';
    this.log.push(`${setup.request} ${setup.value} ${setup.index} ${bytes}`.trim());
    return {status: 'ok'};
  }

  transferIn(endpoint, length) {
    assert.equal(endpoint, 1);
    assert.equal(length, 64);
    return new Promise((resolve, reject) => {
      this.waiting = {resolve, reject};
      this.serve();
    });
  }

  async transferOut(endpoint, chunk) {
    assert.equal(endpoint, 2);
    this.sent.push(...chunk);
    return {status: 'ok', bytesWritten: chunk.length};
  }

  async close() {
    this.opened = false;
    this.log.push('close');
    this.waiting?.reject(new Error('AbortError'));
    this.waiting = null;
  }

  // Bytes from the unit, an empty transfer among them as a device may send.
  feed(bytes) {
    this.queue.push(new Uint8Array(0), bytes);
    this.serve();
  }

  serve() {
    if (!this.waiting || !this.queue.length) return;
    const bytes = this.queue.shift();
    const {resolve} = this.waiting;
    this.waiting = null;
    resolve({status: 'ok', data: new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength)});
  }
}

function usb(device) {
  const u = new EventTarget();
  u.filters = null;
  u.requestDevice = async ({filters}) => { u.filters = filters; return device; };
  u.getDevices = async () => [device];
  return u;
}

test('WebUSB on Android, Web Serial elsewhere', () => {
  const serial = new EventTarget();
  const u = usb(new Device());
  assert.equal(serialApi({usb: u, serial, userAgent: LINUX}), serial);
  const mine = serialApi({usb: u, serial, userAgent: ANDROID});
  assert.notEqual(mine, serial);
  assert.equal(serialApi({usb: u, userAgent: ANDROID}), mine);
  assert.equal(serialApi({userAgent: LINUX}), null);
  assert.equal(serialApi(undefined), null);
});

test('the unit\'s port opened over WebUSB, the frames both ways, then closed', async () => {
  const device = new Device();
  const u = usb(device);
  const serial = serialApi({usb: u, userAgent: ANDROID});
  const port = await serial.requestPort({filters: [FILTER]});
  assert.deepEqual(u.filters, [{vendorId: 0x1915, productId: 0x8523}]);
  assert.deepEqual(port.getInfo(), {usbVendorId: 0x1915, usbProductId: 0x8523});
  assert.deepEqual(await serial.getPorts(), [port]);

  const cable = new Cable(port);
  const frames = [];
  cable.onFrame = (frame) => frames.push([...frame]);
  device.feed(slip(Uint8Array.of(9, 9, 9)));  // queued before the page came: dropped
  await cable.open();
  // 115200 as four bytes, least first; one stop bit, no parity, 8 bits; then DTR.
  assert.deepEqual(device.log, ['open', 'c1', 'claim 0', 'claim 1',
    '32 0 0 0,194,1,0,0,0,8', '34 1 0']);

  device.feed(slip(Uint8Array.of(1, 0xC0, 2)));
  await new Promise((resolve) => setTimeout(resolve, 10));
  assert.deepEqual(frames, [[1, 0xC0, 2]]);

  await cable.send(Uint8Array.of(4, 0xDB, 5));
  assert.deepEqual(device.sent, [...slip(Uint8Array.of(4, 0xDB, 5))]);

  await cable.close();
  assert.deepEqual(device.log.slice(-2), ['34 0 0', 'close']);
  assert.equal(port.readable, null);
});

test('the cable pulled: the port told, as Web Serial tells it', async () => {
  const device = new Device();
  const u = usb(device);
  const serial = serialApi({usb: u, userAgent: ANDROID});
  const port = await serial.requestPort({filters: [FILTER]});
  let told = null;
  serial.addEventListener('disconnect', (event) => { told = event.port; });
  const event = new Event('disconnect');
  event.device = device;
  u.dispatchEvent(event);
  assert.equal(told, port);
});
