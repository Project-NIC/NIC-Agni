<div align="center">

# The phone's page

**A web page that sets the unit up over Bluetooth or the USB cable, from a phone or a computer.**

↑ [NIC-Agni](../README.md)

</div>

---

A page for Chrome or Edge, using Web Bluetooth, or on the USB cable Web Serial, or WebUSB on an
Android phone. Why it is as it is stands in [`PRINCIPLE.md`](../PRINCIPLE.md#the-phone), what goes
over the air and on the cable in [`FRAMES.md`](../FRAMES.md). It is plain HTML, CSS and JavaScript:
nothing is built, and nothing is fetched from elsewhere.

| file | what |
|---|---|
| `index.html`, `page.css` | the page and its look |
| `page.js` | its screen, Web Bluetooth and the cable's port |
| `frames.js` | the frames, the signature and the items' bytes, with no screen and no Bluetooth, so that the tests run it against the firmware |
| `cable.js` | the USB cable: the frames on its serial port as SLIP sends them, and both programs to MCUboot's serial recovery |
| `usbserial.js` | the cable's port: the browser's Web Serial, or on an Android phone the unit's CDC ACM port driven over WebUSB as a Web Serial port |
| `sw.js`, `manifest.webmanifest`, `icon-192.png`, `icon-512.png` | what makes it an app that is installed and works without the internet; the icons are made by `icon.py` |
| `package.json` | tells Node that the scripts are modules; nothing is installed by it |
| `test/` | its tests |

## What it does

- **Connects** to a unit whose window is open, after the hold of Menu at the unit, and reads
  its greeting, its state and its settings once. After that it asks only when a button is
  pressed. *Cable* connects by the USB cable behind the cells' cover, where the browser has Web
  Serial, with no hold at the unit.
- **Shows** the room's temperature and humidity, the set temperature, the output, the cells, the
  clock and the network.
- **Sets every setting** of [`FRAMES.md`](../FRAMES.md#the-settings): the mode and the holiday,
  what runs, the week and the programs P5 to P8, each program's day drawn as the unit draws it,
  the temperatures, the clock's settings, the alarms, the display, the open window, the function
  button, the output, the network, the buttons' rights and their limits. *Save to the unit* sends
  them all at once; a value out of its range is shown and nothing is sent.
- **Sets the unit's clock** from the clock of the phone or the computer.
- **The password:** set, changed or taken off, at least 8 characters. It stays in its field while
  the page is open and is kept nowhere else.
- **Reads the logs:** the events and the boot log, each also saved as a file, and the cells' dips.
- **A factory reset,** and the output switched off by hand switched back on.
- **Writes the firmware** over the cable: both programs, each a `zephyr.signed.bin` of its build,
  in either order; the unit restarts into its loader, takes them and restarts
  ([`FRAMES.md`](../FRAMES.md#the-updates)). Over Bluetooth it does not.
- The page is in English, as the unit's menu is.

## Serving it

Web Bluetooth, Web Serial and an installed app want a page served over HTTPS or from
`localhost`. To try it on a computer with Bluetooth or the cable:

```
python3 -m http.server 8000 -d page
```

and open `http://localhost:8000` in Chrome or Edge. Where the page is served from for the units,
and so where the box's QR code leads, is **open**.

## Testing it

From [`firmware/`](../firmware/README.md), with a C compiler and Node 20 or newer:

```
make test-page
```

It builds the firmware's core as a simulated unit (`firmware/tests/unit_host.c`) and runs
`frames.js` against it: the greeting, the reads, the signed writes, what the unit refuses, three
wrong passwords and the lock, a password set, changed and taken off, a holiday to its end, and
`BOOT.LOG`, the unit's own first start's and records packed by NIC-SDK's tool, with Agni's names and
without. It runs `cable.js` too: SLIP, the CRC, CBOR, the loader's lines as `boot_serial.c` reads
them, and both programs written to a stand-in for MCUboot's recovery; and `usbserial.js` against a
stand-in WebUSB device with the unit's two interfaces: its requests, the frames both ways and the
cable pulled.

```
node page/test/browser.mjs
```

runs the page itself in Chromium, by Playwright where it is installed, with Web Bluetooth and
Web Serial stood in for by objects that hand each frame to the same simulated unit: connecting,
saving, a value out of its range, the holiday, the password asked of the next connection, the
logs, the factory reset, and the cable's connection. With `SHOTS=<folder>` it keeps pictures of
the screens.

Neither is a phone beside a unit: **the page has spoken through no Bluetooth, no cable and to no
unit,** and no loader of MCUboot's has taken a program from it.
