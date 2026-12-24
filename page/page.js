// The phone's page: its screen, Web Bluetooth and Web Serial. What goes over the air is in
// frames.js; what goes on the USB cable, and the firmware to the loader, in cable.js.
import {Cable, FILTER, writeFirmware} from './cable.js';
import {serialApi} from './usbserial.js';
import {
  COMMAND, FROM_UNIT, ITEM, LAYOUT, Link, MODE, OUTPUT, PASSWORD_LEAST, PROTOCOL, S, SERVICE,
  TO_UNIT, UnitError, changes, check, dayOf, holiday, local, putChanges,
} from './frames.js';

const $ = (id) => document.getElementById(id);
const DAYS = ['Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat', 'Sun'];
const CELLS = ['strong', 'medium', 'weak', 'empty', 'bad'];
const NETWORK = ['none', 'Zigbee, joined', 'Zigbee, not joined', 'a Bluetooth listener',
  'Thread, joined', 'Thread, not joined'];

let link = null;      // the connection
let device = null;
let cable = null;     // the USB cable's port, where the connection is on it
let settings = null;  // the settings as the form has them
let kept = null;      // as the unit has them
let state = null;
let keyFor = null;    // the password text the link's key was worked out from

function el(tag, props = {}, ...children) {
  const e = Object.assign(document.createElement(tag), props);
  e.append(...children);
  return e;
}

function say(text, bad = false) {
  $('status').textContent = text;
  $('status').classList.toggle('bad', bad);
}

const signed = (v) => v << 24 >> 24;
const two = (n) => String(n).padStart(2, '0');

// A time of day as the unit's clock shows it, by 24 hours or by 12.
function clockText(hour, minute) {
  if (!settings || !settings[S.HOURS]) return `${hour}:${two(minute)}`;
  return `${hour % 12 || 12}:${two(minute)} ${hour < 12 ? 'AM' : 'PM'}`;
}

function dateText(d) {
  return `${DAYS[(d.getUTCDay() + 6) % 7]} ${d.getUTCDate()}.${d.getUTCMonth() + 1}.`;
}

// ---- the settings' form: a control a byte, built from this table ----

const number = (lo, hi, step, perUnit, unit = '', isSigned = false) =>
  ({kind: 'number', lo, hi, step, perUnit, unit, isSigned});
const degrees = (lo, hi) => number(lo / 2, hi / 2, 0.5, 2, '°C');
const choice = (...words) => ({kind: 'choice', words});
const valued = (...pairs) =>  // a choice whose bytes are not 0, 1, 2 ...
  ({kind: 'choice', words: pairs.map((p) => p[1]), values: pairs.map((p) => p[0])});
const onOff = choice('off', 'on');

const SECTIONS = [
  ['Temperatures', [
    ['Sun', S.SUN, degrees(10, 60)],
    ['Moon', S.MOON, degrees(10, 60)],
    ['Snowflake', S.SNOW, degrees(10, 34)],
    ['Hysteresis ±', S.HYST, number(0.1, 5, 0.1, 10, '°C')],
    ['Sensor\'s offset', S.OFFSET, number(-3, 3, 0.1, 10, '°C', true)],
  ]],
  ['Clock', [
    ['Hours', S.HOURS, choice('24', '12')],
    ['Zone', S.ZONE, number(-12, 14, 1, 1, 'h from UTC', true)],
    ['Summer time', S.SUMMER, choice('off', 'auto')],
    ['DCF77', S.DCF77, onOff],
  ]],
  ['Alarms', [
    ['Alarm 1', S.ALARM1, onOff],
    ['Days', S.ALARM1_DAYS, {kind: 'days'}],
    ['Time', S.ALARM1_HOUR, {kind: 'time'}],
    ['Alarm 2', S.ALARM2, onOff],
    ['Days', S.ALARM2_DAYS, {kind: 'days'}],
    ['Time', S.ALARM2_HOUR, {kind: 'time'}],
    ['Sound', S.SOUND, choice('1', '2', '3', '4', '5', '6', '7', '8')],
    ['Volume', S.VOLUME, valued([1, '1'], [2, '2'], [3, '3'], [4, '4'], [5, 'rising'])],
    ['Light while ringing', S.RING_LIGHT, choice('off', 'blinks', 'lit')],
    ['Snooze', S.SNOOZE, valued([0, 'off'], [5, '5 min'], [10, '10 min'], [15, '15 min'])],
  ]],
  ['Display', [
    ['Step', S.SHOWN, choice('0.1 °C', '0.25 °C', '0.5 °C', '1 °C')],
    ['Units', S.UNITS, choice('°C', '°F')],
    ['Blink', S.BLINK, onOff],
    ['Front light', S.LIGHT, choice('off', 'at a press', 'in the dark')],
    ['Brightness', S.BRIGHT, number(0, 100, 10, 0.1, '%')],
    ['Dynamic', S.DYNAMIC, onOff],
    ['Threshold', S.LUX, number(0, 255, 1, 1, 'lux')],
    ['Lights for', S.LIGHT_S, number(0, 255, 1, 1, 's')],
  ]],
  ['Open window', [['Open window', S.WINDOW, onOff]]],
  ['Function button', [
    ['Button', S.FUNCTION, onOff],
    ['Raise by', S.RAISE, degrees(1, 10)],
    ['For', S.RAISE_HOURS, number(1, 24, 1, 1, 'h')],
  ]],
  ['Output', [
    ['Use', S.OUTPUT, choice('heating', 'thermometer', 'cooling')],
    ['When off', S.WHEN_OFF, choice('nothing', 'snowflake')],
  ]],
  ['Network', [['Network', S.NETWORK, choice('none', 'Zigbee', 'Bluetooth listener', 'Thread')]]],
  ['Buttons', [
    ['Rights', S.RIGHTS, choice('free', 'within limits', 'locked')],
    ['Lowest', S.LOWEST, degrees(10, 60)],
    ['Highest', S.HIGHEST, degrees(10, 60)],
  ]],
];

const fills = [];  // what shows the settings again in each control

function changed() {
  const same = kept && settings.every((b, i) => b === kept[i]);
  $('save').disabled = $('undo').disabled = same;
  document.querySelectorAll('.fault').forEach((e) => e.classList.remove('fault'));
  showPrograms();
  showHoliday();
}

function select(words, get, set, values) {
  const e = el('select');
  words.forEach((w, i) => e.append(el('option', {value: values ? values[i] : i, textContent: w})));
  e.addEventListener('change', () => {
    set(Number(e.value));
    fill();
  });
  fills.push(() => {
    e.value = get();
  });
  return e;
}

function control(at, kind) {
  if (kind.kind === 'choice') {
    return select(kind.words, () => settings[at], (v) => {
      settings[at] = v;
    }, kind.values);
  }
  if (kind.kind === 'number') {
    const e = el('input', {type: 'number', min: kind.lo, max: kind.hi, step: kind.step});
    e.addEventListener('change', () => {
      const v = Math.min(kind.hi, Math.max(kind.lo, Number(e.value) || 0));
      settings[at] = Math.round(v * kind.perUnit) & 255;
      fill();
    });
    fills.push(() => {
      const raw = kind.isSigned ? signed(settings[at]) : settings[at];
      e.value = Math.round(raw / kind.perUnit * 100) / 100;
    });
    return el('span', {}, e, kind.unit ? ` ${kind.unit}` : '');
  }
  if (kind.kind === 'days') {
    const box = el('span', {className: 'days'});
    DAYS.forEach((d, i) => {
      const c = el('input', {type: 'checkbox'});
      c.addEventListener('change', () => {
        settings[at] = c.checked ? settings[at] | 1 << i : settings[at] & ~(1 << i);
        fill();
      });
      fills.push(() => {
        c.checked = !!(settings[at] >> i & 1);
      });
      box.append(el('label', {}, c, d));
    });
    return box;
  }
  const e = el('input', {type: 'time'});  // an hour's byte and then a minute's
  e.addEventListener('change', () => {
    const [h, m] = (e.value || '0:0').split(':').map(Number);
    settings.set([h, m], at);
    fill();
  });
  fills.push(() => {
    e.value = `${two(settings[at])}:${two(settings[at + 1])}`;
  });
  return e;
}

function section(title, ...children) {
  return el('details', {}, el('summary', {textContent: title}), ...children);
}

function row(label, e, at) {
  const r = el('div', {className: 'field'}, el('span', {textContent: label}), e);
  const first = e.matches('input, select') ? e : e.querySelector('input, select');
  if (first) first.setAttribute('aria-label', label);
  if (at !== undefined) r.dataset.at = at;
  return r;
}

// ---- the mode and the holiday ----

function buildMode() {
  const mode = select(['program', 'sun', 'moon', 'snowflake', 'holiday'], () => settings[S.MODE],
    (v) => {
      settings[S.MODE] = v;
    });
  mode.id = 'mode';
  const days = el('input', {id: 'holiday-days', type: 'number', min: 1, max: 99, step: 1});
  const temp = el('input', {id: 'holiday-temp', type: 'number', min: 5, max: 30, step: 0.5});
  days.addEventListener('change', () => {
    settings[S.HOLIDAY_DAYS] = Math.min(99, Math.max(1, Math.round(Number(days.value)) || 1));
    fill();
  });
  temp.addEventListener('change', () => {
    const v = Math.min(30, Math.max(5, Number(temp.value) || 12));
    settings[S.HOLIDAY_TEMP] = Math.round(v * 2);
    fill();
  });
  fills.push(() => {
    days.value = settings[S.HOLIDAY_DAYS];
    temp.value = settings[S.HOLIDAY_TEMP] / 2;
  });
  const start = el('button', {id: 'holiday-start', type: 'button', textContent: 'Start it'});
  start.addEventListener('click', () => {
    if (!state || !state.clock) return say('Set the unit\'s clock first.', true);
    if (settings[S.OUTPUT] === OUTPUT.COOLING) return say('No holiday while it cools.', true);
    holiday(settings, state.clock, settings[S.HOLIDAY_DAYS], settings[S.HOLIDAY_TEMP]);
    fill();
    return say('The holiday starts when it is saved to the unit.');
  });
  return Object.assign(section('Mode and holiday',
    row('Mode', mode, S.MODE),
    el('h3', {textContent: 'Holiday'}),
    row('Days', days, S.HOLIDAY_DAYS),
    row('Temperature', el('span', {}, temp, ' °C'), S.HOLIDAY_TEMP),
    el('p', {id: 'holiday-note'}),
    el('p', {className: 'row'}, start)), {open: true});
}

function showHoliday() {
  const running = settings[S.MODE] === MODE.HOLIDAY;
  $('mode').options[MODE.HOLIDAY].hidden = !running;
  let note = 'No clock in the unit: a holiday wants it set.';
  if (running) {
    const end = new Date(Date.UTC(2000 + settings[S.HOLIDAY_YEAR], settings[S.HOLIDAY_MONTH] - 1,
      settings[S.HOLIDAY_DAY]));
    note = `A holiday to ${dateText(end)} The program runs again from the start of that day; `
      + 'another mode ends it sooner.';
  } else if (state && state.clock) {
    const end = local(state.clock, settings);
    end.setUTCDate(end.getUTCDate() + settings[S.HOLIDAY_DAYS]);
    note = `Started now, it holds to ${dateText(end)}`;
  }
  $('holiday-note').textContent = note;
}

// ---- the week and the programs ----

function bar(id) {
  const b = el('div', {className: 'bar', id});
  for (let i = 0; i < 48; i++) b.append(el('i'));
  return el('div', {className: 'day'}, b,
    el('div', {className: 'hours'}, ...[0, 6, 12, 18, 24].map((h) => el('span', {}, `${h}`))));
}

function buildProgram() {
  const names = ['P1', 'P2', 'P3', 'P4', 'P5', 'P6', 'P7', 'P8'];
  const week = el('div', {className: 'week'});
  DAYS.forEach((d, i) => {
    const s = select(names, () => settings[S.WEEK + i], (v) => {
      settings[S.WEEK + i] = v;
    });
    s.id = `day${i}`;
    week.append(el('label', {}, d, s));
  });
  const many = el('select', {id: 'many', ariaLabel: 'The program for the days beside'});
  names.forEach((n, i) => many.append(el('option', {value: i, textContent: n})));
  const group = (text, from, to) => {
    const b = el('button', {type: 'button', textContent: text});
    b.addEventListener('click', () => {
      for (let d = from; d <= to; d++) settings[S.WEEK + d] = Number(many.value);
      fill();
    });
    return b;
  };
  const programs = el('div');
  names.forEach((name, p) => {
    const block = el('div', {className: 'program'}, el('h3', {textContent: name}), bar(`bar${p}`));
    if (p < 4) {
      block.append(el('p', {id: `fixed${p}`, className: 'note'}));
    } else {
      for (let i = 0; i < 8; i++) {
        const time = el('select', {id: `p${p}t${i}`, ariaLabel: `${name}, change ${i + 1}, from`});
        time.append(el('option', {value: -1, textContent: '--:--'}));
        for (let h = 0; h < 48; h++) time.append(el('option', {value: h}));
        const what = el('select', {id: `p${p}w${i}`, ariaLabel: `${name}, change ${i + 1}, to`});
        what.append(el('option', {value: 1, textContent: 'sun'}),
          el('option', {value: 0, textContent: 'moon'}));
        const take = () => {
          const list = [];
          for (let k = 0; k < 8; k++) {
            const half = Number($(`p${p}t${k}`).value);
            if (half >= 0) list.push({half, sun: $(`p${p}w${k}`).value === '1'});
          }
          putChanges(settings, p, list);
          fill();
        };
        time.addEventListener('change', take);
        what.addEventListener('change', take);
        block.append(el('div', {className: 'change'}, el('span', {}, `${i + 1}`), time, what));
      }
    }
    programs.append(block);
  });
  fills.push(() => {
    for (let p = 0; p < 8; p++) {
      const list = changes(settings, p);
      if (p < 4) {
        $(`fixed${p}`).textContent = list.map((c) =>
          `${clockText(c.half >> 1, c.half % 2 * 30)} ${c.sun ? 'sun' : 'moon'}`).join(', ');
        continue;
      }
      for (let i = 0; i < 8; i++) {
        const time = $(`p${p}t${i}`);
        for (let h = 0; h < 48; h++) {
          time.options[h + 1].textContent = clockText(h >> 1, h % 2 * 30);
        }
        time.value = list[i] ? list[i].half : -1;
        $(`p${p}w${i}`).value = list[i] && !list[i].sun ? 0 : 1;
        $(`p${p}w${i}`).disabled = !list[i];
      }
    }
  });
  return section('Program',
    row('Runs', select(['week', 'Z', 'T'], () => settings[S.PROGRAM], (v) => {
      settings[S.PROGRAM] = v;
    }), S.PROGRAM),
    el('h3', {textContent: 'Week'}), week,
    el('p', {className: 'row'}, many, group('Mon–Fri', 0, 4), group('Sat–Sun', 5, 6),
      group('All', 0, 6)),
    el('p', {className: 'note', textContent: 'A program changed is changed on every day that '
      + 'has it. P1 to P4 are fixed.'}),
    programs);
}

function showPrograms() {
  for (let p = 0; p < 8; p++) {
    const day = dayOf(settings, p);
    const ticks = $(`bar${p}`).children;
    for (let i = 0; i < 48; i++) {
      ticks[i].className = day[i] === null ? '' : day[i] ? 'sun' : 'moon';
    }
  }
}

function build() {
  const box = $('sections');
  box.append(buildMode(), buildProgram());
  for (const [title, fields] of SECTIONS) {
    box.append(section(title, ...fields.map(([label, at, kind]) =>
      row(label, control(at, kind), at))));
  }
}

function fill() {
  for (const f of fills) f();
  changed();
}

// ---- what the unit says of itself ----

function showState() {
  const s = state;
  const list = [
    ['Room', s.room === null ? 'no reading' : `${s.room.toFixed(2)} °C`],
    ['Humidity', `${s.humidity.toFixed(0)} %`],
    ['Set', `${s.set.toFixed(1)} °C${s.held ? ', held by a raise' : ''}`],
    ['Output', s.offByHand ? 'switched off by hand' : s.on ? 'on' : 'off'],
    ['Cells', `${CELLS[s.cells] || s.cells}, ${s.rest} mV at rest, `
      + `${s.headroom} mV of headroom`],
    ['Clock', 'not set'],
    ['Network', NETWORK[s.network] || `${s.network}`],
  ];
  if (s.clock) {
    const d = local(s.clock, kept || settings);
    list[5][1] = `${dateText(d)} ${clockText(d.getUTCHours(), d.getUTCMinutes())}`;
  }
  $('state').replaceChildren(...list.flatMap(([k, v]) =>
    [el('dt', {textContent: k}), el('dd', {textContent: v})]));
  $('output-on').hidden = !s.offByHand;
}

function showGreeting() {
  const g = link.greeting;
  $('versions').replaceChildren(
    el('dt', {textContent: 'Firmware'}), el('dd', {textContent: g.firmware}),
    el('dt', {textContent: 'Frames'}), el('dd', {textContent: `version ${g.protocol}`}),
    el('dt', {textContent: 'Settings'}), el('dd', {textContent: `layout ${g.layout}`}));
  $('key-section').hidden = !g.password;
  $('no-password').hidden = !g.password;
  $('set-password').textContent = g.password ? 'Change the password' : 'Set the password';
  $('password-note').textContent = g.password
    ? 'A password is set. Every change is signed with it; it never goes over the air.'
    : 'No password is set: whoever opens the window at the unit can change its settings.';
}

// ---- what is asked of the unit ----

// One thing at a time, its failure said in the status line.
async function doing(text, work) {
  say(text);
  document.body.classList.add('busy');
  try {
    const done = await work();
    say(typeof done === 'string' ? done : 'Done.');
  } catch (e) {
    if (e instanceof UnitError && e.code === 2) {
      keyFor = null;
      say('Wrong password. After three wrong tries the unit locks for 10 minutes.', true);
    } else if (e instanceof UnitError && e.code === 3) {
      say(`The unit is locked for ${Math.ceil(e.seconds / 60)} more minutes.`, true);
    } else {
      say(e.message.replace(/^./, (c) => c.toUpperCase()) + '.', true);
    }
  } finally {
    document.body.classList.remove('busy');
  }
}

// The key before a write, where the unit has a password.
async function withKey() {
  if (!link.greeting.password || keyFor === $('key').value) return;
  if (!$('key').value) {
    $('key').focus();
    throw new Error('this unit has a password: type it first');
  }
  say('Working out the key…');
  await link.password($('key').value);
  keyFor = $('key').value;
}

async function readAll() {
  state = await link.state();
  kept = await link.read(ITEM.SETTINGS);
  settings = kept.slice();
  fill();
  showState();
}

async function connect() {
  device = await navigator.bluetooth.requestDevice({filters: [{services: [SERVICE]}]});
  device.addEventListener('gattserverdisconnected', gone);
  try {
    return await greet();
  } catch (e) {
    device.removeEventListener('gattserverdisconnected', gone);
    device.gatt.disconnect();
    link = null;
    throw e;
  }
}

async function greet() {
  const gatt = await device.gatt.connect();
  const service = await gatt.getPrimaryService(SERVICE);
  const to = await service.getCharacteristic(TO_UNIT);
  const from = await service.getCharacteristic(FROM_UNIT);
  const mine = new Link((frame) =>
    (to.writeValueWithResponse ? to.writeValueWithResponse(frame) : to.writeValue(frame)));
  from.addEventListener('characteristicvaluechanged', (event) => {
    const v = event.target.value;
    mine.received(new Uint8Array(v.buffer, v.byteOffset, v.byteLength));
  });
  link = mine;
  await from.startNotifications();
  return welcome();
}

// The USB cable, by Web Serial or on an Android phone by WebUSB: the unit's port picked, opened,
// and the same frames on it.
async function connectCable() {
  const port = await serialApi().requestPort({filters: [FILTER]});
  const mine = new Cable(port);
  await mine.open();
  cable = mine;
  link = new Link((frame) => mine.send(frame));
  mine.onFrame = (frame) => link?.received(frame);
  mine.done.then(() => cable === mine && gone());
  try {
    return await welcome();
  } catch (e) {
    cable = link = null;
    await mine.close();
    throw e;
  }
}

async function welcome() {
  const g = await link.greet();
  keyFor = null;
  if (g.protocol !== PROTOCOL || g.layout !== LAYOUT) {
    throw new Error(`the unit speaks version ${g.protocol} with settings of layout ${g.layout}; `
      + `this page knows ${PROTOCOL} and ${LAYOUT}`);
  }
  showGreeting();
  await readAll();
  $('main').hidden = false;
  $('firmware-section').hidden = !cable;
  $('connect').textContent = 'Disconnect';
  $('cable').hidden = true;
  return `Connected${cable ? ' by the cable' : ''}: firmware ${g.firmware}.`;
}

function ended() {
  link = cable = null;
  $('main').hidden = true;
  $('connect').textContent = 'Connect';
  $('cable').hidden = !serialApi();
}

function gone() {
  const byCable = cable !== null;
  ended();
  say(byCable ? 'The cable\'s connection ended.'
    : 'The connection ended. Hold Menu on the unit for 5 s again, then press Connect.');
}

function hangUp() {
  if (!cable) return device.gatt.disconnect();
  const was = cable;
  cable = null;
  return was.close().then(() => {
    ended();
    say('Disconnected.');
  });
}

$('connect').addEventListener('click', () => {
  if (link) return hangUp();
  return doing('Looking for the unit…', connect);
});

$('cable').addEventListener('click', () => doing('Opening the cable…', connectCable));

$('read').addEventListener('click', () => doing('Reading…', readAll));

$('clock').addEventListener('click', () => doing('Setting the clock…', async () => {
  await withKey();
  await link.setClock();
  state = await link.state();
  showState();
  showHoliday();
}));

$('output-on').addEventListener('click', () => doing('Switching on…', async () => {
  await withKey();
  await link.command(COMMAND.OUTPUT_ON);
  state = await link.state();
  showState();
}));

$('settings').addEventListener('submit', (event) => {
  event.preventDefault();
  const at = check(settings);
  if (at >= 0) {
    const field = [...document.querySelectorAll('[data-at]')]
      .filter((e) => Number(e.dataset.at) <= at).pop();
    if (field) {
      field.classList.add('fault');
      field.closest('details').open = true;
    }
    const why = at === S.HIGHEST ? 'the lowest is above the highest'
      : at === S.MODE ? 'neither the snowflake nor a holiday while it cools'
        : at >= S.P5 ? 'a program\'s changes must each be later than the one before'
          : 'a value is out of its range';
    say(`Not saved: ${why}.`, true);
    return;
  }
  doing('Saving…', async () => {
    await withKey();
    await link.write(ITEM.SETTINGS, settings);
    kept = settings.slice();
    state = await link.state();
    fill();
    showState();
    return 'Saved to the unit.';
  });
});

$('undo').addEventListener('click', () => {
  settings = kept.slice();
  fill();
});

async function newPassword(text) {
  await withKey();
  say('Working out the key…');
  await link.newPassword(text);
  keyFor = $('key').value = text || '';
  $('new1').value = $('new2').value = '';
  showGreeting();
}

$('set-password').addEventListener('click', () => {
  const text = $('new1').value;
  if (text.length < PASSWORD_LEAST) {
    return say(`A password has at least ${PASSWORD_LEAST} characters.`, true);
  }
  if (text !== $('new2').value) return say('The two passwords differ.', true);
  return doing('Setting the password…', async () => {
    await newPassword(text);
    return 'The password is set.';
  });
});

$('no-password').addEventListener('click', () => doing('Taking the password off…', async () => {
  await newPassword(null);
  return 'The unit has no password now.';
}));

function show(text, name) {
  $('log').textContent = text;
  $('log').hidden = false;
  const a = $('download');
  a.hidden = !name;
  if (name) {
    a.href = URL.createObjectURL(new Blob([text], {type: 'text/plain'}));
    a.download = name;
  }
}

$('events').addEventListener('click', () => doing('Reading the events…', async () => {
  const text = await link.events();
  show(text || 'No events kept.', text && 'EVENTS.LOG');
}));

$('dips').addEventListener('click', () => doing('Reading the dips…', async () => {
  const dips = await link.dips();
  show(dips.map((d) => `${d.time ? new Date(d.time * 1000).toISOString().replace('.000', '')
    : 'no clock'}  bottom ${d.bottom} mV  peak ${d.peak} mV  ${d.temperature.toFixed(2)} °C`)
    .join('\n') || 'No dips kept.', '');
}));

$('bootlog').addEventListener('click', () => doing('Reading the boot log…', async () => {
  const text = await link.bootLog();
  show(text || 'The unit keeps no starts yet.', text && 'BOOT.LOG');
}));

$('factory').addEventListener('click', () => {
  if (!window.confirm('Clear the settings, the programs and the password?')) return;
  doing('Resetting…', async () => {
    await withKey();
    await link.command(COMMAND.FACTORY_RESET);
    await link.greet();
    keyFor = null;
    $('key').value = '';
    showGreeting();
    await readAll();
    return 'The unit is as it came.';
  });
});

// Both programs to the loader: the unit asked to restart into it, its port closed and gone, then
// the programs written and the unit restarted.
async function bytesOf(input) {
  const file = input.files[0];
  if (!file || !file.size) throw new Error('pick both programs first');
  return new Uint8Array(await file.arrayBuffer());
}

function portGone(port, ms) {
  const serial = serialApi();
  return new Promise((resolve) => {
    const done = () => {
      clearTimeout(late);
      serial.removeEventListener('disconnect', seen);
      resolve();
    };
    const seen = (event) => (event.port ?? event.target) === port && done();
    const late = setTimeout(done, ms);
    serial.addEventListener('disconnect', seen);
  });
}

$('write-firmware').addEventListener('click', () => doing('Writing the firmware…', async () => {
  const first = await bytesOf($('first'));
  const second = await bytesOf($('second'));
  await withKey();
  await writeFirmware(async () => {
    const was = cable;
    await link.command(COMMAND.LOADER);
    const going = portGone(was.port, 2000);
    cable = null;
    await was.close();
    ended();
    await going;
  }, first, second, (part) => say(`Writing both programs: ${Math.round(part * 100)} %`));
  return 'Both programs written; the unit restarts. Press Cable again in a few seconds.';
}));

build();
if (!navigator.bluetooth) $('connect').disabled = true;
$('cable').hidden = !serialApi();
if (!navigator.bluetooth && !serialApi()) {
  say('This browser has neither Web Bluetooth nor Web Serial. Use Chrome or Edge on Android, '
    + 'Windows, macOS or ChromeOS.', true);
} else if (!navigator.bluetooth) {
  say('This browser has no Web Bluetooth: plug the USB cable in behind the cells\' cover and '
    + 'press Cable.');
}
if ('serviceWorker' in navigator) navigator.serviceWorker.register('sw.js');
