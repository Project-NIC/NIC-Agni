// The USB cable's port as the page reaches it: the browser's own Web Serial, or on an Android
// phone WebUSB, as Chrome on Android reaches no USB serial port by Web Serial (FRAMES.md, Over the
// cable). The unit's port, its program's and its loader's alike, is a CDC ACM one (USB CDC 1.1):
// here it is driven over WebUSB as a Web Serial port, by the steps of Google's web-serial-polyfill:
// the device opened, its control and data interfaces claimed, the line coding set and DTR raised.
// A computer keeps Web Serial, as its own driver holds the port.

const COMM = 2;  // the control interface's class
const DATA = 10;  // the data interface's class
const SET_LINE_CODING = 0x20;
const SET_CONTROL_LINE_STATE = 0x22;
const DTR = 1;

function find(device, kind) {
  for (const i of device.configurations[0].interfaces) {
    if (i.alternates[0].interfaceClass === kind) return i;
  }
  throw new Error(`the unit's port has no interface of class ${kind}`);
}

// One device as a Web Serial port: open, close, getInfo, readable and writable.
class UsbPort {
  constructor(device) {
    this.device = device;
    this.readable = null;
    this.writable = null;
  }

  getInfo() {
    return {usbVendorId: this.device.vendorId, usbProductId: this.device.productId};
  }

  async open({baudRate}) {
    const d = this.device;
    this.control = find(d, COMM);
    const data = find(d, DATA);
    const ends = data.alternates[0].endpoints;
    const from = ends.find((e) => e.direction === 'in');
    const to = ends.find((e) => e.direction === 'out');
    await d.open();
    try {
      if (d.configuration === null) await d.selectConfiguration(1);
      await d.claimInterface(this.control.interfaceNumber);
      await d.claimInterface(data.interfaceNumber);
      const coding = new DataView(new ArrayBuffer(7));  // one stop bit, no parity, 8 bits
      coding.setUint32(0, baudRate, true);
      coding.setUint8(6, 8);
      await this.request(SET_LINE_CODING, 0, coding.buffer);
      await this.request(SET_CONTROL_LINE_STATE, DTR);
    } catch (e) {
      await d.close().catch(() => {});
      throw e;
    }
    // A transfer that brings nothing is asked again, as the stream asks no more of a pull that
    // queued nothing.
    this.readable = new ReadableStream({
      pull: async (controller) => {
        try {
          for (;;) {
            const got = await d.transferIn(from.endpointNumber, from.packetSize);
            if (got.status !== 'ok') throw new Error(`USB: ${got.status}`);
            const v = got.data;
            if (v?.byteLength) {
              controller.enqueue(new Uint8Array(v.buffer, v.byteOffset, v.byteLength));
              return;
            }
          }
        } catch (e) {
          this.readable = null;
          controller.error(e);
        }
      },
    });
    this.writable = new WritableStream({
      write: (chunk) => d.transferOut(to.endpointNumber, chunk),
    });
  }

  async close() {
    await this.readable?.cancel().catch(() => {});
    this.readable = this.writable = null;
    if (!this.device.opened) return;
    await this.request(SET_CONTROL_LINE_STATE, 0).catch(() => {});
    await this.device.close().catch(() => {});
  }

  async request(request, value, data) {
    const index = this.control.interfaceNumber;
    const setup = {requestType: 'class', recipient: 'interface', request, value, index};
    const done = await this.device.controlTransferOut(setup, data);
    if (done.status !== 'ok') throw new Error(`USB: ${done.status}`);
  }
}

// WebUSB as navigator.serial: requestPort, getPorts, and the port's disconnect event, which
// carries the port as event.port.
class UsbSerial extends EventTarget {
  constructor(usb) {
    super();
    this.usb = usb;
    this.ports = new WeakMap();
    usb.addEventListener('connect', (e) => this.tell('connect', e.device));
    usb.addEventListener('disconnect', (e) => this.tell('disconnect', e.device));
  }

  port(device) {
    let p = this.ports.get(device);
    if (!p) this.ports.set(device, p = new UsbPort(device));
    return p;
  }

  tell(type, device) {
    const event = new Event(type);
    event.port = this.port(device);
    this.dispatchEvent(event);
  }

  async requestPort({filters = []} = {}) {
    const usbFilters = filters.map((f) => ({vendorId: f.usbVendorId, productId: f.usbProductId}));
    return this.port(await this.usb.requestDevice({filters: usbFilters}));
  }

  async getPorts() {
    return (await this.usb.getDevices()).map((d) => this.port(d));
  }
}

const chosen = new WeakMap();

// The serial ports' interface this browser gives the page, or null where it has none.
export function serialApi(nav = globalThis.navigator) {
  if (nav?.usb && /Android/.test(nav.userAgent ?? '')) {
    if (!chosen.has(nav.usb)) chosen.set(nav.usb, new UsbSerial(nav.usb));
    return chosen.get(nav.usb);
  }
  return nav?.serial ?? null;
}
