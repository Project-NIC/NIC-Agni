<div align="center">

# Compatibility

**What runs on which system, from which version, and why not elsewhere.**

↑ [NIC-Agni](README.md)

</div>

---

Every line rests on its maker's own page, the sources numbered at the end. **Nothing here has
run on a unit or a phone yet:** there is no board; the firmware is built, and the page is tested
on Linux against a simulated unit. The rest is by the documents alone, each to be tried with the
first units. A dash: not made for it.

## What the user meets

| what | Windows | macOS | Linux | Android | iPhone, iPad | what it needs |
|---|---|---|---|---|---|---|
| **the page over Bluetooth**, Web Bluetooth | Chrome or Edge 86 on [1, 8] | Chrome or Edge 86 on [1, 8] | Chrome 86 on [8], Web Bluetooth turned on by hand, not by default [1] | Chrome 86 on [1, 8] | **no:** Safari and iOS's web view have no Web Bluetooth [1] | Bluetooth LE 4.0; the page installed once, then without the internet; no pairing ([`PRINCIPLE.md`](PRINCIPLE.md#the-phone)) |
| **the page on the USB cable**, Web Serial | Chrome or Edge 89 on [1]; the port by `Usbser.sys`, loaded by itself [2] | Chrome or Edge 89 on [1]; the system's own driver, no Apple page found | Chrome 89 on [1]; the kernel's `cdc-acm`; the user in the port's group, `dialout` by systemd's rules [3] | — | — | the cable in, the cells' cover off; Firefox 151 on has Web Serial too [1], tried in none |
| **the page on the USB cable from a phone**, WebUSB | — | — | — | Chrome 86 on [1, 8]; a phone whose port works as a host [4]; the user lets the page use the device as it asks | **no:** Safari has no WebUSB [1] | a cable from the phone's USB-C to the unit's, or an adapter; the steps of a CDC ACM port in the page's own `page/usbserial.js` |
| **a new firmware through the page**, MCUboot's serial recovery on the cable | as the page on the cable | as the page on the cable | as the page on the cable | as the page on the cable from a phone | **no:** as above | the unit started with the cable in, MCUboot waiting 3 s for the page's first frame ([`BM20E.md`](BM20E.md#the-port)); tried against a simulated recovery, on no unit yet |
| **a new firmware from a computer**, the same recovery | an SMP client on a computer: AuTerm, mcumgr-client, smpmgr or mcumgr-toolkit [5]; the port as above | as Windows | as Windows | — | — | the cable in, MCUboot waiting its 3 s, as above; tried with none of them |
| **the first firmware, through the programmer's pads** | Windows 11 x64; Windows 10 at Nordic's lowest tier [6] | macOS 15; 13, 14 and 26 at the lowest tier [6] | Ubuntu 24.04 x64; 22.04 at the middle tier [6] | — | — | an SWD probe with Tag-Connect's TC2030-CTX-NL cable, and Nordic's nRF Util |

## The networks

The unit is one network's device at a time, through a gateway the user already has; no program of
its own runs on the gateway ([`PRINCIPLE.md`](PRINCIPLE.md#the-network)).

| network | the unit | what it needs | tried |
|---|---|---|---|
| Zigbee 3.0 | a sleepy end device, the Zigbee Cluster Library's clusters a thermostat uses | a coordinator and a mains-powered parent near the unit; a gateway that takes the standard thermostat clusters; whether a gateway's software asks a description of the unit of its own is **open** | no |
| Thread with Matter | the clusters of Nordic's thermostat sample | a Matter controller and a Thread border router; joined over Bluetooth LE with the setup code | no |
| a Bluetooth listener | BTHome v2 in advertisements, not encrypted | anything that reads BTHome v2 | no |

## Why not elsewhere

- **An iPhone or an iPad:** Safari and the iOS web view have neither Web Bluetooth, nor Web Serial,
  nor WebUSB [1], and the unit has no application of its own.
- **Firefox and Safari over Bluetooth:** neither has Web Bluetooth [1].
- **Chrome's own Web Serial on an Android phone:** from 138 to 147 it reached Bluetooth's serial
  ports alone, from 148 USB's too [1], with only the ports a phone's maker exposes (Chromium,
  *Intent to Ship: Web Serial API on Android*); the page takes WebUSB on every Android phone
  ([`WHY.md`](WHY.md#the-link-to-the-phone)).
- **A program over Bluetooth:** the unit takes a program over the cable alone
  ([`WHY.md`](WHY.md#the-link-to-the-phone)).

## Building and testing

| what | where | what it needs | tried |
|---|---|---|---|
| the firmware: Zigbee's and Matter's programs and MCUboot | Windows 11 x64, macOS 26 ARM64, Ubuntu 24.04 LTS x64 [7] | the nRF Connect SDK v3.4.2 with the Zigbee R23 add-on v2.0.0, fetched by `firmware/tools/ncs.sh`; NIC-SDK | built on Linux; run on no unit |
| the firmware's core on a computer, `make test` | a computer with a C compiler and Python 3 | ([`firmware/README.md`](firmware/README.md)) | Linux, GCC 13.3, Python 3.13 |
| the page's tests, `make test-page` | a computer with Node 20 or later | nothing installed ([`page/README.md`](page/README.md)) | Linux, Node 22 |
| the page in a browser, `page/test/browser.mjs` | a computer with Node and Playwright's Chromium | Web Bluetooth and Web Serial simulated | Linux, Node 22 |
| the checks, `tools/check.py` | a computer with Python 3 | — | Linux, Python 3.13 |

## Sources

1. MDN, browser-compat-data: `api/Bluetooth.json`, `api/Serial.json` and `api/USB.json`, fetched
   21 December 2026 ([github.com/mdn](https://github.com/mdn/browser-compat-data/tree/main/api)).
2. Microsoft, USB device class drivers included in Windows
   ([learn.microsoft.com](https://learn.microsoft.com/en-us/windows-hardware/drivers/usbcon/supported-usb-classes)).
3. systemd, `rules.d/50-udev-default.rules.in`: `tty[A-Z]*[0-9]`, `ttyACM0` among them, given the
   group `dialout`
   ([github.com/systemd/systemd](https://github.com/systemd/systemd/blob/main/rules.d/50-udev-default.rules.in)).
4. Android 15 Compatibility Definition, 7.7.2, USB host mode: "if device implementations include
   a USB port supporting host mode", they "MUST implement the Android USB host API"
   ([source.android.com](https://source.android.com/docs/compatibility/15/android-15-cdd)).
5. Zephyr, MCUmgr, its list of tools and libraries
   ([docs.zephyrproject.org](https://docs.zephyrproject.org/latest/services/device_mgmt/mcumgr.html)).
6. Nordic, nRF Connect SDK v3.4.2, *Requirements reference*, "Supported operating systems
   (proprietary tools)", Tier 1 to 3.
7. The same, "Supported operating systems (firmware)".
8. MDN, `Element.replaceChildren()`, which the page uses, in Chrome and Edge from 86
   ([developer.mozilla.org](https://developer.mozilla.org/en-US/docs/Web/API/Element/replaceChildren));
   Web Bluetooth alone is older, from 56 on Android and 70 on Windows, and WebUSB from 61 [1].
