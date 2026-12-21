// The page's frames against a simulated unit: the firmware's core on a computer, built by
// `make build/unit_host` in ../../firmware and spoken to a line at a time.
//   make test-page        in ../../firmware
import assert from 'node:assert/strict';
import {spawn} from 'node:child_process';
import {createInterface} from 'node:readline';
import {test} from 'node:test';
import {fileURLToPath} from 'node:url';

import {
  BOOT_NAMES, COMMAND, ITEM, Link, MODE, S, SETTINGS_SIZE, UnitError, bootLogText, changes, check,
  crc32,
  dayOf, holiday, local, putChanges, summer,
} from '../frames.js';

const hex = (bytes) => [...bytes].map((b) => b.toString(16).padStart(2, '0')).join('');
const unhex = (text) => Uint8Array.from(text.match(/../g) || [], (h) => parseInt(h, 16));

// The simulated unit: a line to it, and the frames it sent back.
class Unit {
  constructor() {
    const path = fileURLToPath(new URL('../../firmware/build/unit_host', import.meta.url));
    this.process = spawn(path, {stdio: ['pipe', 'pipe', 'inherit']});
    this.lines = createInterface({input: this.process.stdout})[Symbol.asyncIterator]();
  }

  async line(text) {
    this.process.stdin.write(`${text}\n`);
    const frames = [];
    for (;;) {
      const {value, done} = await this.lines.next();
      if (done || value === '.') return frames;
      frames.push(unhex(value));
    }
  }

  link(options) {
    const link = new Link(async (frame) => {
      for (const f of await this.line(hex(frame))) link.received(f);
    }, {timeout: 300, ...options});
    return link;
  }

  end() {
    this.process.stdin.end();
  }
}

const THURSDAY = Date.UTC(2026, 11, 17, 12, 21) / 1000;  // 13:21 by the unit's UTC+1

test('the check of zlib', () => {
  assert.equal(crc32(new TextEncoder().encode('123456789')), 0xCBF43926);
});

test('summer time by the EU', () => {
  assert.equal(summer(Date.UTC(2026, 2, 29, 0, 59, 59) / 1000), false);
  assert.equal(summer(Date.UTC(2026, 2, 29, 1) / 1000), true);
  assert.equal(summer(Date.UTC(2026, 9, 25, 0, 59, 59) / 1000), true);
  assert.equal(summer(Date.UTC(2026, 9, 25, 1) / 1000), false);
});

test('a unit as it comes: read, set and read back', async () => {
  const unit = new Unit();
  const link = unit.link();
  await assert.rejects(link.read(ITEM.GREETING), /does not answer/);  // no window yet
  await unit.line('open');
  const g = await link.greet();
  assert.deepEqual([g.protocol, g.firmware, g.layout, g.password], [1, '0.9.0', 6, false]);

  let state = await link.state();
  assert.deepEqual([state.room, state.humidity, state.set, state.clock], [20.5, 45, 17, 0]);
  assert.deepEqual([state.cells, state.rest, state.on, state.offByHand], [0, 3200, false, false]);

  const s = await link.read(ITEM.SETTINGS);
  assert.equal(s.length, SETTINGS_SIZE);
  assert.equal(check(s), -1);
  assert.deepEqual(changes(s, 4), [{half: 12, sun: true}, {half: 44, sun: false}]);
  assert.deepEqual(changes(s, 0).length, 4);
  assert.equal(dayOf(s, 4)[11], null);
  assert.equal(dayOf(s, 4)[12], true);
  assert.equal(dayOf(s, 4)[47], false);

  // the clock, then the sun at 22 C, Monday to Friday on P6 with its own two changes
  await link.setClock(THURSDAY);
  s[S.SUN] = 44;
  for (let d = 0; d < 5; d++) s[S.WEEK + d] = 5;
  putChanges(s, 5, [{half: 28, sun: false}, {half: 10, sun: true}, {half: 28, sun: true},
    {half: 40, sun: false}]);
  assert.equal(check(s), -1);
  await link.write(ITEM.SETTINGS, s);
  const back = await link.read(ITEM.SETTINGS);
  assert.deepEqual(back, s);
  assert.deepEqual(changes(back, 5),
    [{half: 10, sun: true}, {half: 28, sun: true}, {half: 40, sun: false}]);
  await unit.line('go 10');
  state = await link.state();
  assert.equal(state.clock, THURSDAY + 10);
  assert.equal(state.set, 22);  // Thursday 13:21 on P6: the sun
  assert.equal(local(state.clock, back).getUTCHours(), 13);

  // what the unit refuses, the page's own check names
  const wrong = back.slice();
  wrong[S.SUN] = 5;
  assert.equal(check(wrong), S.SUN);
  await assert.rejects(link.write(ITEM.SETTINGS, wrong), (e) => e instanceof UnitError
    && e.code === 4);
  wrong[S.SUN] = 44;
  wrong.set([30, 0, 0xFE, 0x7F, 30, 0, 0xFF, 0x7F], S.P5);  // two changes at one time
  assert.equal(check(wrong), S.P5 + 4);
  await assert.rejects(link.write(ITEM.SETTINGS, wrong), (e) => e.code === 4);
  await link.write(ITEM.SETTINGS, back);  // a refusal spends no signature

  // a holiday of 3 days at 12 C, and the program again by itself
  const end = holiday(back, state.clock, 3, 24);
  assert.deepEqual([end.getUTCMonth() + 1, end.getUTCDate()], [12, 20]);
  await link.write(ITEM.SETTINGS, back);
  await unit.line('go 10');
  assert.equal((await link.state()).set, 12);
  await unit.line(`go ${3 * 86400}`);
  await unit.line('open');
  await link.greet();
  assert.equal((await link.read(ITEM.SETTINGS))[S.MODE], MODE.PROGRAM);

  // the output off by hand, and back on; the raise; the logs
  await unit.line('off');
  assert.equal((await link.state()).offByHand, true);
  await link.command(COMMAND.OUTPUT_ON);
  assert.equal((await link.state()).offByHand, false);
  await unit.line('raise');
  assert.equal((await link.state()).held, true);
  await unit.line('event');
  assert.match(await link.events(), /event=lid\n/);
  assert.ok(Array.isArray(await link.dips()));
  // The first start, its run not over, no settings kept yet.
  assert.equal(await link.bootLog(),
    'start=1 reset=power fw=0.9.0 image=confirmed+first_run cell=3200mV temp=21C '
    + 'steps=clock:0,usb:0,parts:0,radio:0,settings:0:absent,sensor:0,cells:0,display:0 '
    + 'took=10ms\n');
  unit.end();
});

test('the password: set, asked, wrong three times, changed, taken off', async () => {
  const unit = new Unit();
  await unit.line('open');
  let link = unit.link();
  await link.greet();
  await link.setClock(THURSDAY);
  await link.newPassword('correct horse');
  assert.equal(link.greeting.password, true);
  await link.setClock(THURSDAY + 1);  // the same connection goes on with the new key

  await unit.line('close');
  await unit.line('open');
  link = unit.link();
  assert.equal((await link.greet()).password, true);
  await assert.rejects(link.setClock(THURSDAY), (e) => e.code === 2);  // no password given
  await link.password('wrong horse');
  await assert.rejects(link.setClock(THURSDAY), (e) => e.code === 2);
  await assert.rejects(link.setClock(THURSDAY), (e) => e.code === 2);
  await assert.rejects(link.setClock(THURSDAY), (e) => e.code === 3 && e.seconds > 590);
  await assert.rejects(link.state(), (e) => e.code === 3);  // locked, reads too

  await unit.line('go 600');
  await unit.line('open');
  link = unit.link();
  await link.greet();
  await link.password('correct horse');
  await link.setClock(THURSDAY + 700);
  await link.newPassword('another one!');
  await link.setClock(THURSDAY + 701);

  await unit.line('close');
  await unit.line('open');
  link = unit.link();
  await link.greet();
  await link.password('correct horse');
  await assert.rejects(link.setClock(THURSDAY), (e) => e.code === 2);
  await link.password('another one!');
  await link.newPassword(null);
  assert.equal((await link.greet()).password, false);
  await link.setClock(THURSDAY + 702);  // a key of zeros again
  unit.end();
});

// Four records packed by NIC-SDK's tools/bootlog.py, the second damaged, and its text of them.
const RECORDS =
  '9d0100000402ff31010402054d3c2b1a00000000ee0cfc030300b4800420ff7f074001a002c000e0' +
  '00e000e000e000e0ffff0107f4a201005f000000a353f4459c01000000000115000402004d3c2b1a' +
  '83ad976b500f15ff03000c000200b4005f000400160000e000e000e000e000e0410002ff00000000' +
  'a2080000e4b3a3a79e0100000100ff00000300000000000000000000000080ff00e000e000e000e0' +
  '00e000e000e000e000e000e000e000e00000ffff00000000ffffffff89ec6eeb9c01000000000115' +
  '010402004d3c2b1a83ad976b500f15ff03000c000200b4005f000400160000e000e000e000e000e0' +
  '410002ff00000000a2080000e4b3a3a7';

test('BOOT.LOG as the shared tool writes it', () => {
  assert.equal(bootLogText(unhex(RECORDS)),
    'start=412 reset=power pmic=bit0 fw=1.4.2 commit=1a2b3c4d image=confirmed '
    + 'utc=2027-03-15T09:21:07Z cell=3920mV temp=21C '
    + 'steps=s0:3,s1:12,s2:2,s3:180,s4:95,s5:4,s6:22,s7:-,s8:-,s9:-,s10:-,s11:- took=650ms '
    + 'end=switch own0=2 ran=2210s\n'
    + 'start=413 reset=bit2+bit9 fw=1.4.2 commit=1a2b3c4d image=confirmed+first_run '
    + 'cell=3310mV temp=-4C steps=s0:3,s1:180:error,s2:4:absent,s3:8191+:timeout,s4:7:wrong,'
    + 's5:1:r5,s6:2:r6,s7:-,s8:-,s9:-,s10:-,s11:- took=655350+ms errno=5 end=fault fatal=3 '
    + 'pc=0001A2F4 own0=1 own1=7 ran=95s\n'
    + 'start=414 reset=bit0 fw=0.3.0 '
    + 'steps=s0:-,s1:-,s2:-,s3:-,s4:-,s5:-,s6:-,s7:-,s8:-,s9:-,s10:-,s11:-\n');
  // With Agni's names: its eight steps only, words for the bits, the reason and the program.
  assert.equal(bootLogText(unhex(RECORDS), BOOT_NAMES).split('\n').slice(1).join('\n'),
    'start=413 reset=dog1+lpcomp fw=1.4.2 commit=1a2b3c4d image=confirmed+first_run '
    + 'cell=3310mV temp=-4C steps=clock:3,usb:180:error,parts:4:absent,radio:8191+:timeout,'
    + 'settings:7:wrong,sensor:1:r5,cells:2:r6,display:- took=655350+ms errno=5 end=fault '
    + 'fatal=kernel_oops pc=0001A2F4 program=zigbee ran=95s\n'
    + 'start=414 reset=resetpin fw=0.3.0 '
    + 'steps=clock:-,usb:-,parts:-,radio:-,settings:-,sensor:-,cells:-,display:-\n');
});
