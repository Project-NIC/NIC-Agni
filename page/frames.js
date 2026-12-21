// The phone's page: the frames, the signature and the items' bytes, as FRAMES.md has them.
// No screen and no Bluetooth here: a link is given the function that sends a frame, and is told
// each frame that comes, so the same code runs in the page and in the tests.

export const SERVICE = 'd6f30001-7393-4a87-a84a-d79b32975f20';
export const TO_UNIT = 'd6f30002-7393-4a87-a84a-d79b32975f20';
export const FROM_UNIT = 'd6f30003-7393-4a87-a84a-d79b32975f20';

export const PROTOCOL = 1;
export const LAYOUT = 6;
export const SETTINGS_SIZE = 182;
export const ROUNDS = 600000;  // PBKDF2's rounds, as OWASP gives for HMAC-SHA-256
export const PASSWORD_LEAST = 8;

export const ITEM = {
  STATE: 0, SETTINGS: 1, PASSWORD: 2, EVENTS: 3, BOOTLOG: 4, DIPS: 5, CLOCK: 6, COMMAND: 7,
  GREETING: 8,
};
export const COMMAND = {LOADER: 1, FACTORY_RESET: 2, OUTPUT_ON: 3};
export const ERROR = {WAY: 1, SIGNATURE: 2, LOCKED: 3, CONTENTS: 4, UNKNOWN: 5};

const OP = {READ: 1, PART: 2, END: 3, ERROR: 4};
const DATA = 17;

// The settings' bytes (FRAMES.md, The settings).
export const S = {
  LAYOUT: 0, MODE: 1, SUN: 2, MOON: 3, SNOW: 4, HYST: 5, OFFSET: 6, LOWEST: 7, HIGHEST: 8,
  RIGHTS: 9, SHOWN: 10, UNITS: 11, HOURS: 12, ZONE: 13, SUMMER: 14, LIGHT: 15, BRIGHT: 16,
  DYNAMIC: 17, LUX: 18, LIGHT_S: 19, BLINK: 20, WINDOW: 21, FUNCTION: 22, OUTPUT: 23,
  NETWORK: 24, DCF77: 25, ALARM1: 26, ALARM1_DAYS: 27, ALARM1_HOUR: 28, ALARM1_MIN: 29,
  ALARM2: 30, ALARM2_DAYS: 31, ALARM2_HOUR: 32, ALARM2_MIN: 33, SOUND: 34, VOLUME: 35,
  PROGRAM: 36, WHEN_OFF: 37, WEEK: 38, HOLIDAY_DAYS: 45, HOLIDAY_TEMP: 46, HOLIDAY_YEAR: 47,
  HOLIDAY_MONTH: 48, HOLIDAY_DAY: 49, RAISE_HOURS: 50, RAISE: 51, P5: 52,
  RING_LIGHT: 180, SNOOZE: 181,
};
export const MODE = {PROGRAM: 0, SUN: 1, MOON: 2, SNOWFLAKE: 3, HOLIDAY: 4};
export const OUTPUT = {HEATING: 0, THERMOMETER: 1, COOLING: 2};
export const SUN = 0x7FFE;
export const MOON = 0x7FFF;
export const UNUSED = 0xFFFF;
export const OWN_CHANGES = 8;

// P1 to P4, fixed: the half hours at which the sun and then the moon begin.
export const FIXED = [
  [[14, true], [18, false], [36, true], [46, false]],
  [[14, true], [18, false], [24, true], [28, false], [36, true], [46, false]],
  [[16, true], [46, false]],
  [[14, true], [38, false]],
];

export class UnitError extends Error {
  constructor(code, seconds = 0) {
    super(['', 'the unit does not take this item this way', 'a wrong password',
      'the window is locked', 'the unit refused the contents',
      'the unit does not know this'][code] || `error ${code}`);
    this.code = code;
    this.seconds = seconds;
  }
}

let table;
export function crc32(bytes) {
  if (!table) {
    table = new Uint32Array(256);
    for (let n = 0; n < 256; n++) {
      let c = n;
      for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1;
      table[n] = c >>> 0;
    }
  }
  let c = 0xFFFFFFFF;
  for (const b of bytes) c = table[(c ^ b) & 0xFF] ^ (c >>> 8);
  return (c ^ 0xFFFFFFFF) >>> 0;
}

const u16 = (b, at) => b[at] | b[at + 1] << 8;
const i16 = (b, at) => u16(b, at) << 16 >> 16;
const u32 = (b, at) => (b[at] | b[at + 1] << 8 | b[at + 2] << 16 | b[at + 3] << 24) >>> 0;
const p32 = (v) => Uint8Array.of(v & 255, v >>> 8 & 255, v >>> 16 & 255, v >>> 24 & 255);

function joined(parts) {
  const out = new Uint8Array(parts.reduce((n, p) => n + p.length, 0));
  let at = 0;
  for (const p of parts) {
    out.set(p, at);
    at += p.length;
  }
  return out;
}

// The key a password gives: PBKDF2 with HMAC-SHA-256 of the password, in Unicode's NFC form as
// UTF-8, and the 16 B the page once added to it.
export async function keyOf(password, salt, rounds = ROUNDS) {
  const text = new TextEncoder().encode(password.normalize('NFC'));
  const base = await crypto.subtle.importKey('raw', text, 'PBKDF2', false, ['deriveBits']);
  const bits = await crypto.subtle.deriveBits(
    {name: 'PBKDF2', hash: 'SHA-256', salt, iterations: rounds}, base, 256);
  return new Uint8Array(bits);
}

async function hmac(key, bytes) {
  const k = await crypto.subtle.importKey('raw', key, {name: 'HMAC', hash: 'SHA-256'}, false,
    ['sign']);
  return new Uint8Array(await crypto.subtle.sign('HMAC', k, bytes));
}

// One connection to a unit. send(frame) hands a frame to the unit and resolves when it has gone;
// received(frame) is called with each frame the unit notifies.
export class Link {
  constructor(send, {timeout = 8000, rounds = ROUNDS} = {}) {
    this.send = send;
    this.timeout = timeout;
    this.rounds = rounds;
    this.queue = Promise.resolve();
    this.inbox = [];
    this.wake = null;
    this.greeting = null;
    this.key = new Uint8Array(32);  // a unit without a password has a key of zeros
    this.counter = 0;
  }

  received(frame) {
    this.inbox.push(Uint8Array.from(frame));
    if (this.wake) this.wake();
  }

  // One read or write at a time, in the order asked.
  alone(work) {
    const run = this.queue.then(work, work);
    this.queue = run.catch(() => {});
    return run;
  }

  // The next frame from the unit, waited for where none has come yet.
  async next() {
    while (!this.inbox.length) {
      await new Promise((resolve, reject) => {
        const late = setTimeout(() => {
          this.wake = null;
          reject(new Error('the unit does not answer'));
        }, this.timeout);
        this.wake = () => {
          clearTimeout(late);
          this.wake = null;
          resolve();
        };
      });
    }
    return this.inbox.shift();
  }

  // The unit's answer to what was just sent: the item's bytes and its end, or an error.
  async answer(item) {
    const parts = [];
    for (;;) {
      const frame = await this.next();
      if (frame.length < 3 || frame[1] !== item) continue;  // of a read ended before
      if (frame[0] === OP.ERROR) {
        throw new UnitError(frame[3], frame.length >= 6 ? u16(frame, 4) : 0);
      }
      if (frame[0] === OP.PART) {
        if (frame[2] !== (parts.length & 255)) throw new Error('a part of the answer is lost');
        parts.push(frame.subarray(3));
      } else if (frame[0] === OP.END && frame.length >= 11) {
        return {bytes: joined(parts), length: u32(frame, 3), crc: u32(frame, 7)};
      }
    }
  }

  read(item) {
    return this.alone(async () => {
      this.inbox.length = 0;
      await this.send(Uint8Array.of(OP.READ, item, 0));
      const {bytes, length, crc} = await this.answer(item);
      if (bytes.length !== length || crc32(bytes) !== crc) {
        throw new Error('the answer came damaged');
      }
      return bytes;
    });
  }

  // The greeting, read first: the versions, whether a password is set, and a new challenge.
  async greet() {
    const g = await this.read(ITEM.GREETING);
    if (g.length !== 37) throw new Error('the greeting is not as this page knows it');
    this.greeting = {
      protocol: g[0], firmware: `${g[1]}.${g[2]}.${g[3]}`, layout: g[4],
      salt: g.slice(5, 21), challenge: g.slice(21, 37),
    };
    this.greeting.password = this.greeting.salt.some((b) => b !== 0);
    this.counter = 0;
    if (!this.greeting.password) this.key = new Uint8Array(32);
    return this.greeting;
  }

  // The password the person typed, for the writes to come; a wrong one shows at the first write.
  async password(text) {
    this.key = await keyOf(text, this.greeting.salt, this.rounds);
  }

  write(item, bytes) {
    return this.alone(async () => {
      const head = joined([this.greeting.challenge, p32(this.counter), Uint8Array.of(item),
        p32(bytes.length), bytes]);
      const signature = (await hmac(this.key, head)).subarray(0, 16);
      let part = 0;
      this.inbox.length = 0;
      for (let at = 0; at < bytes.length; at += DATA, part++) {
        await this.send(joined([Uint8Array.of(OP.PART, item, part & 255),
          bytes.subarray(at, at + DATA)]));
      }
      await this.send(joined([Uint8Array.of(OP.END, item, part & 255), signature]));
      const {length, crc} = await this.answer(item);
      if (length !== bytes.length || crc !== crc32(bytes)) {
        throw new Error('the unit took something else');
      }
      this.counter++;
    });
  }

  // A new password, signed with the one before; none gives the unit back its key of zeros.
  async newPassword(text) {
    const salt = new Uint8Array(16);
    let key = new Uint8Array(32);
    if (text !== null) {
      do crypto.getRandomValues(salt); while (!salt.some((b) => b !== 0));
      key = await keyOf(text, salt, this.rounds);
    }
    await this.write(ITEM.PASSWORD, joined([key, salt]));
    this.key = key;
    this.greeting.salt = salt;
    this.greeting.password = text !== null;
  }

  setClock(utc = Math.floor(Date.now() / 1000)) {
    return this.write(ITEM.CLOCK, p32(utc));
  }

  command(c) {
    return this.write(ITEM.COMMAND, Uint8Array.of(c));
  }

  async state() {
    const b = await this.read(ITEM.STATE);
    return {
      room: i16(b, 0) === -32768 ? null : i16(b, 0) / 100,
      humidity: u16(b, 2) / 100,
      set: i16(b, 4) / 100,
      on: !!(b[6] & 1), offByHand: !!(b[6] & 2), held: !!(b[6] & 4),
      cells: b[7], rest: u16(b, 8), headroom: i16(b, 10),
      clock: u32(b, 12), network: b[16],
    };
  }

  async dips() {
    const b = await this.read(ITEM.DIPS);
    const out = [];
    for (let at = 0; at + 10 <= b.length; at += 10) {
      out.push({time: u32(b, at), bottom: u16(b, at + 4), peak: u16(b, at + 6),
        temperature: i16(b, at + 8) / 100});
    }
    return out;
  }

  async events() {
    return new TextDecoder().decode(await this.read(ITEM.EVENTS));
  }

  async bootLog() {
    return bootLogText(await this.read(ITEM.BOOTLOG), BOOT_NAMES);
  }
}

// The settings as they are checked by the unit: the byte at fault, or -1.
export function check(s) {
  const range = [
    [S.LAYOUT, LAYOUT, LAYOUT], [S.MODE, 0, 4], [S.SUN, 10, 60], [S.MOON, 10, 60],
    [S.SNOW, 10, 34], [S.HYST, 1, 50], [S.LOWEST, 10, 60], [S.HIGHEST, 10, 60],
    [S.RIGHTS, 0, 2], [S.SHOWN, 0, 3], [S.UNITS, 0, 1], [S.HOURS, 0, 1], [S.SUMMER, 0, 1],
    [S.LIGHT, 0, 2], [S.DYNAMIC, 0, 1], [S.BLINK, 0, 1], [S.WINDOW, 0, 1],
    [S.FUNCTION, 0, 1], [S.OUTPUT, 0, 2], [S.NETWORK, 0, 3], [S.DCF77, 0, 1],
    [S.ALARM1, 0, 1], [S.ALARM1_DAYS, 0, 0x7F], [S.ALARM1_HOUR, 0, 23], [S.ALARM1_MIN, 0, 59],
    [S.ALARM2, 0, 1], [S.ALARM2_DAYS, 0, 0x7F], [S.ALARM2_HOUR, 0, 23], [S.ALARM2_MIN, 0, 59],
    [S.SOUND, 0, 7], [S.VOLUME, 1, 5], [S.PROGRAM, 0, 2], [S.WHEN_OFF, 0, 1],
    ...[0, 1, 2, 3, 4, 5, 6].map((d) => [S.WEEK + d, 0, 7]),
    [S.HOLIDAY_DAYS, 1, 99], [S.HOLIDAY_TEMP, 10, 60], [S.HOLIDAY_YEAR, 0, 99],
    [S.HOLIDAY_MONTH, 1, 12], [S.HOLIDAY_DAY, 1, 31], [S.RAISE_HOURS, 1, 24], [S.RAISE, 1, 10],
    [S.RING_LIGHT, 0, 2], [S.SNOOZE, 0, 15],
  ];
  if (s.length !== SETTINGS_SIZE) return 0;
  for (const [at, lo, hi] of range) if (s[at] < lo || s[at] > hi) return at;
  const signed = (v) => v << 24 >> 24;
  if (signed(s[S.OFFSET]) < -30 || signed(s[S.OFFSET]) > 30) return S.OFFSET;
  if (signed(s[S.ZONE]) < -12 || signed(s[S.ZONE]) > 14) return S.ZONE;
  if (s[S.SNOOZE] % 5) return S.SNOOZE;
  if (s[S.LOWEST] > s[S.HIGHEST]) return S.HIGHEST;
  if (s[S.OUTPUT] === OUTPUT.COOLING && s[S.MODE] >= MODE.SNOWFLAKE) return S.MODE;
  if (s[S.BRIGHT] > 10) return S.BRIGHT;
  for (let p = 4; p < 8; p++) {
    let last = -1;
    let ended = false;
    for (let i = 0; i < OWN_CHANGES; i++) {
      const at = S.P5 + (p - 4) * 32 + i * 4;
      const minute = u16(s, at);
      if (minute === UNUSED) {
        ended = true;
        continue;
      }
      const sets = u16(s, at + 2);
      if (ended || minute >= 1440 || minute % 30 || minute <= last
          || (sets !== SUN && sets !== MOON)) return at;
      last = minute;
    }
  }
  return -1;
}

// A program's changes, P5 to P8 as program 4 to 7 from the settings, P1 to P4 fixed: a list of
// {half, sun}, the half hour of the day from 0 and whether the sun begins there.
export function changes(s, program) {
  if (program < 4) return FIXED[program].map(([half, sun]) => ({half, sun}));
  const out = [];
  for (let i = 0; i < OWN_CHANGES; i++) {
    const at = S.P5 + (program - 4) * 32 + i * 4;
    if (u16(s, at) !== UNUSED) out.push({half: u16(s, at) / 30, sun: u16(s, at + 2) === SUN});
  }
  return out;
}

// P5 to P8 written into the settings: the changes put in time order, of two at one time the
// later one, the unused places last.
export function putChanges(s, program, list) {
  const byHalf = new Map();
  for (const c of list) byHalf.set(c.half, c.sun);
  const sorted = [...byHalf].sort((a, b) => a[0] - b[0]).slice(0, OWN_CHANGES);
  for (let i = 0; i < OWN_CHANGES; i++) {
    const at = S.P5 + (program - 4) * 32 + i * 4;
    const c = sorted[i];
    const minute = c ? c[0] * 30 : UNUSED;
    const sets = c ? (c[1] ? SUN : MOON) : 0;
    s.set([minute & 255, minute >> 8, sets & 255, sets >> 8], at);
  }
}

// A program's day as 48 half hours: true the sun, false the moon, null what the day before left.
export function dayOf(s, program) {
  const out = new Array(48).fill(null);
  for (const c of changes(s, program)) out.fill(c.sun, c.half);
  return out;
}

// Summer time by the EU's rule, as the unit counts it: from the last Sunday of March to the last
// Sunday of October, each at 1:00 UTC.
export function summer(utc) {
  const year = new Date(utc * 1000).getUTCFullYear();
  const lastSunday = (month) => {
    const end = new Date(Date.UTC(year, month + 1, 0, 1));
    return end.getTime() / 1000 - end.getUTCDay() * 86400;
  };
  return utc >= lastSunday(2) && utc < lastSunday(9);
}

// The unit's own time of day: a Date whose UTC fields read the unit's local time.
export function local(utc, s) {
  const zone = s[S.ZONE] << 24 >> 24;
  return new Date((utc + zone * 3600 + (s[S.SUMMER] && summer(utc) ? 3600 : 0)) * 1000);
}

// A holiday of so many days from the unit's today, written into the settings with its mode.
export function holiday(s, utc, days, temp) {
  const end = local(utc, s);
  end.setUTCDate(end.getUTCDate() + days);
  s[S.HOLIDAY_DAYS] = days;
  s[S.HOLIDAY_TEMP] = temp;
  s[S.HOLIDAY_YEAR] = end.getUTCFullYear() - 2000;
  s[S.HOLIDAY_MONTH] = end.getUTCMonth() + 1;
  s[S.HOLIDAY_DAY] = end.getUTCDate();
  s[S.MODE] = MODE.HOLIDAY;
  return end;
}

const RESULT = ['', 'absent', 'wrong', 'timeout', 'error', 'r5', 'r6'];
const END = ['unknown', 'fault', 'watchdog', 'assert', 'restart', 'switch', 'command', 'cell',
  'alone', 'not_on'];

// Agni's names in BOOT.LOG, as firmware/core/boot.h keeps the record: the bits of the nRF54LM20A's
// RESETREAS, the steps of the start, Zephyr's fatal reasons, and the program in its own byte 0.
export const BOOT_NAMES = {
  reset: ['resetpin', 'dog0', 'dog1', 'ctrlapsoft', 'ctrlaphard', 'ctrlappin', 'sreq', 'lockup',
    'off', 'lpcomp', 'dif', 'grtc', 'nfc', 'sectamper', 'vbus'],
  step: ['clock', 'usb', 'parts', 'radio', 'settings', 'sensor', 'cells', 'display'],
  fatal: ['cpu_exception', 'spurious_irq', 'stack_chk_fail', 'kernel_oops', 'kernel_panic'],
  own: ['program'],
  ownWord: [['', 'zigbee', 'thread']],
};

// BOOT.LOG from the records a unit gave, as NIC-SDK's BOOTLOG.md writes it: the starts oldest
// first, a record whose check fails left out, the newest one's run not over. Without names, as
// for a unit that names nothing; with them, a bit without a name as bitN, a step without one
// left out, a value without a word as its number, an own byte without a key left out.
export function bootLogText(bytes, names = null) {
  const good = [];
  for (let at = 0; at + 64 <= bytes.length; at += 64) {
    const b = bytes.subarray(at, at + 64);
    if (crc32(b.subarray(0, 60)) === u32(b, 60)) good.push(b);
  }
  good.sort((a, b) => u32(a, 0) - u32(b, 0));
  const bits = (v, count, of) => {
    const set = [];
    for (let i = 0; i < count; i++) if (v >> i & 1) set.push(of?.[i] || `bit${i}`);
    return set.join('+');
  };
  const word = (v, words) => words?.[v] || `${v}`;
  const hex = (v) => v.toString(16).padStart(8, '0');
  return good.map((b, n) => {
    const o = [`start=${u32(b, 0)}`, `reset=${bits(u16(b, 4), 16, names?.reset) || 'power'}`];
    if (b[6] !== 0 && b[6] !== 0xFF) o.push(`pmic=${bits(b[6], 8, names?.pmic)}`);
    o.push(`fw=${b[8]}.${b[9]}.${b[10]}`);
    if (u32(b, 12)) o.push(`commit=${hex(u32(b, 12))}`);
    const image = [b[7] & 16 && 'confirmed', b[7] & 32 && 'first_run'].filter(Boolean);
    if (image.length) o.push(`image=${image.join('+')}`);
    if (u32(b, 16)) {
      o.push(`utc=${new Date(u32(b, 16) * 1000).toISOString().replace('.000', '')}`);
    }
    if (u16(b, 20)) o.push(`cell=${u16(b, 20)}mV`);
    if (b[22] !== 0x80) o.push(`temp=${b[22] << 24 >> 24}C`);
    const steps = [];
    for (let i = 0; i < 12; i++) {
      if (names && !names.step?.[i]) continue;
      const name = names ? names.step[i] : `s${i}`;
      const w = u16(b, 24 + 2 * i);
      const ms = w & 8191;
      steps.push(w >> 13 === 7 ? `${name}:-`
        : `${name}:${ms}${ms === 8191 ? '+' : ''}${w >> 13 ? `:${RESULT[w >> 13]}` : ''}`);
    }
    o.push(`steps=${steps.join(',')}`);
    if (u16(b, 48)) o.push(`took=${u16(b, 48) * 10}${u16(b, 48) === 0xFFFF ? '+' : ''}ms`);
    if (b[11]) o.push(`errno=${b[11]}`);
    if (n < good.length - 1) {
      const end = b[7] & 15;
      o.push(`end=${end < END.length ? END[end] : `end${end}`}`);
      if (b[23] !== 0xFF) o.push(`fatal=${word(b[23], names?.fatal)}`);
      if (u32(b, 52)) o.push(`pc=${hex(u32(b, 52)).toUpperCase()}`);
      for (let k = 0; k < 2; k++) {
        const key = names ? names.own?.[k] : `own${k}`;
        if (b[50 + k] !== 0xFF && key) o.push(`${key}=${word(b[50 + k], names?.ownWord?.[k])}`);
      }
      if (u32(b, 56) !== 0xFFFFFFFF) o.push(`ran=${u32(b, 56)}s`);
    }
    return `${o.join(' ')}\n`;
  }).join('');
}
