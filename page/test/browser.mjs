// The page itself in a browser, against the simulated unit: Chromium by Playwright, its Web
// Bluetooth and Web Serial stood in for by objects that hand each frame to
// ../../firmware/build/unit_host, the serial port's as SLIP sends them.
//   node page/test/browser.mjs            after `make build/unit_host` in firmware/
//   SHOTS=<folder> node page/test/browser.mjs    keeps pictures of the screens too
// It wants Playwright installed; without it, it says so and does nothing.
import assert from 'node:assert/strict';
import {spawn} from 'node:child_process';
import {readFile} from 'node:fs/promises';
import {createServer} from 'node:http';
import {createRequire} from 'node:module';
import {extname, join} from 'node:path';
import {createInterface} from 'node:readline';
import {fileURLToPath} from 'node:url';

import {ITEM, Link, MODE, S} from '../frames.js';

let chromium;
try {
  ({chromium} = createRequire(import.meta.url)('playwright'));
} catch {
  console.log('browser.mjs: Playwright is not installed; nothing run');
  process.exit(0);
}

const here = fileURLToPath(new URL('..', import.meta.url));
const TYPES = {'.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css',
  '.png': 'image/png', '.webmanifest': 'application/manifest+json'};
const server = createServer(async (request, answer) => {
  const path = new URL(request.url, 'http://x').pathname.replace(/\/$/, '/index.html');
  try {
    const body = await readFile(join(here, path));
    answer.writeHead(200, {'content-type': TYPES[extname(path)] || 'text/plain'}).end(body);
  } catch {
    answer.writeHead(404).end();
  }
});
await new Promise((done) => server.listen(0, '127.0.0.1', done));

// The simulated unit: a line to it, and the frames it sent back, as hex.
const unit = spawn(join(here, '../firmware/build/unit_host'),
  {stdio: ['pipe', 'pipe', 'inherit']});
const lines = createInterface({input: unit.stdout})[Symbol.asyncIterator]();
let busy = Promise.resolve();
function line(text) {
  const run = busy.then(async () => {
    if (process.env.FRAMES) console.log('>', text);
    unit.stdin.write(`${text}\n`);
    const frames = [];
    for (;;) {
      const {value, done} = await lines.next();
      if (done || value === '.') return frames;
      if (process.env.FRAMES) console.log('<', value);
      frames.push(value);
    }
  });
  busy = run.catch(() => {});
  return run;
}
const hex = (bytes) => [...bytes].map((b) => b.toString(16).padStart(2, '0')).join('');
const unhex = (text) => Uint8Array.from(text.match(/../g) || [], (h) => parseInt(h, 16));
const beside = new Link(async (frame) => {  // reads past the page, to see what the unit holds
  for (const f of await line(hex(frame))) beside.received(unhex(f));
});

const browser = await chromium.launch();
const shots = process.env.SHOTS;
const context = await browser.newContext({viewport: {width: 400, height: 860},
  deviceScaleFactor: shots ? 2 : 1});
const page = await context.newPage();
const faults = [];
page.on('console', (m) => m.type() === 'error' && faults.push(m.text()));
page.on('pageerror', (e) => faults.push(e.message));
await page.clock.setFixedTime(new Date('2026-12-17T12:21:00Z'));  // 13:21 by the unit's UTC+1
await page.exposeFunction('unitLine', line);
await page.addInitScript(() => {
  const from = new EventTarget();
  from.startNotifications = async () => from;
  const to = {
    async writeValueWithResponse(frame) {
      const text = [...frame].map((b) => b.toString(16).padStart(2, '0')).join('');
      for (const f of await window.unitLine(text)) {
        const bytes = Uint8Array.from(f.match(/../g), (h) => parseInt(h, 16));
        from.value = new DataView(bytes.buffer);
        from.dispatchEvent(new Event('characteristicvaluechanged'));
      }
    },
  };
  const device = new EventTarget();
  device.gatt = {
    connect: async () => ({
      getPrimaryService: async () => ({
        getCharacteristic: async (uuid) => (uuid.startsWith('d6f30002') ? to : from),
      }),
    }),
    disconnect: () => device.dispatchEvent(new Event('gattserverdisconnected')),
  };
  Object.defineProperty(navigator, 'bluetooth',
    {value: {requestDevice: async () => device}, configurable: true});

  // the unit's serial port on the USB cable: SLIP's bytes each way, the cable in as it opens
  const slip = (f) => [0xC0, ...[...f].flatMap((b) => (b === 0xC0 ? [0xDB, 0xDC]
    : b === 0xDB ? [0xDB, 0xDD] : [b])), 0xC0];
  const port = {
    readable: null,
    writable: null,
    getInfo: () => ({usbVendorId: 0x1915, usbProductId: 0x8523}),
    async open() {
      await window.unitLine('cable');
      let into;
      port.readable = new ReadableStream({
        start: (c) => { into = c; },
        cancel: () => { port.readable = null; },
      });
      let frame = [];
      let escaped = false;
      port.writable = new WritableStream({
        async write(chunk) {
          for (const b of chunk) {
            if (b === 0xDB) {
              escaped = true;
            } else if (b !== 0xC0) {
              frame.push(escaped ? (b === 0xDC ? 0xC0 : 0xDB) : b);
              escaped = false;
            } else if (frame.length) {
              const text = frame.map((v) => v.toString(16).padStart(2, '0')).join('');
              frame = [];
              for (const f of await window.unitLine(text)) {
                into.enqueue(Uint8Array.from(slip(f.match(/../g).map((h) => parseInt(h, 16)))));
              }
            }
          }
        },
      });
    },
    async close() {
      port.writable = null;
      await window.unitLine('uncable');
    },
  };
  const serial = new EventTarget();
  serial.requestPort = async () => port;
  serial.getPorts = async () => [port];
  Object.defineProperty(navigator, 'serial', {value: serial, configurable: true});
});

const status = async (text) => {
  try {
    await page.waitForFunction((t) => document.getElementById('status').textContent.includes(t),
      text, {timeout: 20000});
  } catch {
    throw new Error(`waited for "${text}", the page says "${await page.textContent('#status')}"`
      + `; ${faults.join('; ')}`);
  }
};
const shot = async (name, top) => {  // the screen as a phone shows it, from `top` down
  if (!shots) return;
  await page.locator(top).first().evaluate((e) => e.scrollIntoView({block: 'start'}));
  await page.screenshot({path: join(shots, name)});
};
const open = (title) => page.locator('summary', {hasText: title}).first().click();
const field = (at, what = 'input') => page.locator(`[data-at="${at}"] ${what}`).first();

await page.goto(`http://127.0.0.1:${server.address().port}/`);
await status('Hold Menu');
await page.click('#connect');
await status('does not answer');           // no window at the unit yet
await line('open');
await page.click('#connect');
await status('Connected: firmware 0.9.0.');
assert.match(await page.textContent('#state'), /20\.50 °C.*45 %.*17\.0 °C.*strong.*not set/s);
assert.match(await page.textContent('#password-note'), /No password is set/);

// a screen reader names every field; its edge stands out from what lies on both sides, 3:1 (WCAG
// 2.1, 1.4.11), by day and by night
assert.deepEqual(await page.evaluate(() => [...document.querySelectorAll('input, select')]
  .filter((e) => !e.labels.length && !e.getAttribute('aria-label')).map((e) => e.id)), []);
assert.equal(await page.locator('#p4t0').getAttribute('aria-label'), 'P5, change 1, from');
assert.equal(await page.locator('#p4w0').getAttribute('aria-label'), 'P5, change 1, to');
for (const colorScheme of ['light', 'dark']) {
  await page.emulateMedia({colorScheme});
  const [edge, ...sides] = await page.evaluate(() => {
    const light = (css) => css.match(/[\d.]+/g).slice(0, 3).map((v) => v / 255)
      .map((v) => (v <= 0.03928 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4))
      .reduce((sum, v, i) => sum + v * [0.2126, 0.7152, 0.0722][i], 0.05);
    const field = getComputedStyle(document.querySelector('#many'));
    return [field.borderColor, field.backgroundColor,
      getComputedStyle(document.querySelector('main > details, section')).backgroundColor].map(light);
  });
  for (const side of sides) {
    const ratio = Math.max(edge, side) / Math.min(edge, side);
    assert.ok(ratio >= 3, `a field's edge by ${colorScheme}: ${ratio.toFixed(2)}`);
  }
}
await page.emulateMedia({colorScheme: null});

await page.click('#clock');
await status('Done.');
assert.match(await page.textContent('#state'), /Thu 17\.12\. 13:21/);
assert.match(await page.textContent('#holiday-note'), /it holds to Thu 24\.12\./);
await shot('page-now.png', 'header');

// the sun at 22 C; Monday to Friday on P6, its first change at 5:00
await open('Temperatures');
await field(S.SUN).fill('22');
await field(S.SUN).blur();
assert.equal(await page.isDisabled('#save'), false);
await open('Program');
await page.selectOption('#many', '5');
await page.click('button:has-text("Mon–Fri")');
await page.selectOption('#p5t0', '10');
assert.equal(await page.locator('#bar5 i.sun').count(), 44 - 10);
assert.equal(await page.locator('#bar5 i:not(.sun):not(.moon)').count(), 10);
await shot('page-week.png', 'summary:has-text("Program")');
await shot('page-own.png', 'h3:has-text("P5")');
await page.click('#save');
await status('Saved to the unit.');
let s = await beside.read(ITEM.SETTINGS);
assert.equal(s[S.SUN], 44);
assert.deepEqual([...s.slice(S.WEEK, S.WEEK + 7)], [5, 5, 5, 5, 5, 4, 4]);
assert.deepEqual([...s.slice(S.P5 + 32, S.P5 + 36)], [0x2C, 0x01, 0xFE, 0x7F]);
assert.equal(await page.isDisabled('#save'), true);

// a value out of its range is not sent; a holiday of 3 days is
await open('Buttons');
await field(S.LOWEST).fill('25');
await field(S.LOWEST).blur();
await field(S.HIGHEST).fill('20');
await field(S.HIGHEST).blur();
await page.click('#save');
await status('the lowest is above the highest');
await page.click('#undo');
await page.fill('#holiday-days', '3');
await page.locator('#holiday-days').blur();
await page.click('#holiday-start');
await page.click('#save');
await status('Saved to the unit.');
await line('go 10');
await page.click('#read');
await status('Done.');
assert.match(await page.textContent('#state'), /12\.0 °C/);
assert.match(await page.textContent('#holiday-note'), /A holiday to Sun 20\.12\./);
assert.equal(await page.inputValue('#mode'), `${MODE.HOLIDAY}`);
await page.selectOption('#mode', `${MODE.PROGRAM}`);  // another mode ends it sooner
await page.click('#save');
await status('Saved to the unit.');

// a password: set, then asked of the next connection
await open('Password');
await page.fill('#new1', 'short');
await page.click('#set-password');
await status('at least 8 characters');
await page.fill('#new1', 'correct horse');
await page.fill('#new2', 'correct horse');
await page.click('#set-password');
await status('The password is set.');
await shot('page-password.png', '#password-section');
await page.click('#connect');
await status('The connection ended.');
await line('close');
await line('open');
await page.click('#connect');
await status('Connected');
assert.equal(await page.inputValue('#key'), 'correct horse');  // kept while the page is open
await page.fill('#key', '');
await field(S.MOON).fill('16');
await field(S.MOON).blur();
await page.click('#save');
await status('type it first');
await page.fill('#key', 'wrong horse');
await page.click('#save');
await status('Wrong password.');
await page.fill('#key', 'correct horse');
await page.click('#save');
await status('Saved to the unit.');
s = await beside.read(ITEM.SETTINGS);
assert.equal(s[S.MOON], 32);

// the events, and the unit as it came
await line('event');
await open('Information');
await page.click('#events');
await status('Done.');
assert.match(await page.textContent('#log'), /event=lid/);
assert.equal(await page.getAttribute('#download', 'download'), 'EVENTS.LOG');
page.on('dialog', (dialog) => dialog.accept());
await open('Factory reset');
await page.click('#factory');
await status('The unit is as it came.');
s = await beside.read(ITEM.SETTINGS);
assert.deepEqual([s[S.SUN], s[S.MOON], s[S.WEEK]], [42, 34, 4]);
assert.match(await page.textContent('#password-note'), /No password is set/);

// the USB cable: the same frames on the serial port, no window opened at the unit
assert.equal(await page.isHidden('#firmware-section'), true);
await page.click('#connect');
await status('The connection ended.');
await page.click('#cable');
await status('Connected by the cable: firmware 0.9.0.');
assert.equal(await page.isHidden('#firmware-section'), false);
assert.match(await page.textContent('#state'), /strong/);
await page.click('#read');
await status('Done.');
await page.click('#connect');
await status('Disconnected.');
assert.equal(await page.isHidden('#main'), true);

assert.deepEqual(faults, []);
await browser.close();
server.close();
unit.stdin.end();
console.log('browser.mjs: OK');
