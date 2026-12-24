<div align="center">

<img src="pictures/NIC-Agni.jpg" width="600" alt="Agni"/>

★ N.I.C. ★

# NIC-Agni

**English** · [Čeština](README.cs.md) · [Русский](README.ru.md)

**A room thermostat that nobody fiddles with** — a small box on the wall, on two AA cells for years,
set at its own buttons, from a phone with a password or from a local Zigbee or Thread network, and
otherwise left alone. Its buttons may do everything as it comes; only the phone or the gateway locks
them, and no code to find on the internet unlocks them.

[![License: MIT](https://img.shields.io/badge/License-MIT-red.svg)](https://opensource.org/licenses/MIT)
[![License: CERN-OHL-P v2](https://img.shields.io/badge/License-CERN--OHL--P%20v2-red.svg)](https://ohwr.org/cern_ohl_p_v2.txt)
![Version: 0.9 — concept](https://img.shields.io/badge/version-0.9%20concept-blue.svg)

</div>

> ⚠️ **Concept 0.9:** the requirements, the principle and the parts are chosen, and the board is
> written as nets for drawing; the firmware is written for Fanstel's BM20E and builds; the phone's
> page is written and tested on a computer against the firmware; no board is drawn, no unit is
> made, and neither the firmware nor the page has run on one.

## What it is

**What it does.** It keeps a room at the temperature of a week's program by switching a boiler's
input for a room thermostat. It is set at its own buttons, over Bluetooth from a phone or by its USB
cable, with a password, or from the gateway of a local Zigbee network, or of a Thread network with
Matter, with no cloud; once its buttons are locked from the phone or the gateway, nothing outside
the box changes the program. The same unit, its output locked, serves as a thermometer that only
reports.

**For whom.** Anyone who looks after the heating of a workshop or an office where people would
change the setting if they could; or of many rooms at once, in a hotel or a factory, from one local
computer.

**How we know it works.**
- The room follows the program, and the temperature read agrees with a reference thermometer
  within some ±0.3 K, or after one offset.
- Pressing, opening the box or taking the cells out never leaves the heating on.
- One set of AA cells lasts for years.

**What it is not.** It is no smart-home hub and needs no network or cloud, though it can join a
local Zigbee or Thread network. It controls one output.

## The parts

| part | what it is |
|---|---|
| **the unit** | the box on the wall: the processor and its radio in one module, Fanstel's BM20E with Nordic's nRF54LM20A; a display, the sensor, a bistable relay with a changeover contact up to 230 VAC, five buttons in a cross, Menu in the middle, and a sixth, the function button, if fitted |
| **the page** | a web page in the phone's Chrome or Edge, installed as an app, which sets the unit over Bluetooth LE, or by the USB cable from a computer or an Android phone, which also brings a new firmware |
| **the gateway** | optional: a Zigbee gateway on a local computer, or a Matter controller with a Thread border router, or a Bluetooth listener; the unit reports to any of them, takes settings from the Zigbee or the Matter gateway, and its program Z from the Zigbee gateway alone |

## How it works

The processor sleeps almost all the time and wakes every 10 s to read the temperature and the
humidity, compare the temperature with the program and pulse the relay if it must. A fast fall of
the temperature, an open window, stops the heating for a while. It runs from 3.3 V, made from the
two cells by a buck-boost converter; the relay's coil takes its pulse from the cells straight. The
relay is bistable, so it draws nothing between pulses; a small bridge driver turns its one coil both
ways. The display, a memory LCD, always shows and draws a few microamps; any press of a button
lights its front light, where fitted, in a dark room. Holding the Menu button opens the phone's
window for two minutes; the page proves the password with an HMAC of a random number, so the
password never goes over the air. A long hold switches the output off for an emergency, against
frost still heating as set. The other buttons, if fitted, may do everything as it comes, the week's
program too; the phone or the gateway may lock or limit them. On a Zigbee network the unit is a
sleepy end device: it asks its parent for messages every few seconds, and reports as the gateway
sets it, Zigbee's own way; on Thread it is a sleepy Matter device, joined by the setup code that its
display shows as a QR code; a unit on no network uses none of it. The box cannot be used for a
trick: opening the cells' cover, empty cells or a new start leave the output off, and the clock runs
on through a change of cells. Every such event is kept with its time.

## Where to find what

The pages are in English.

| page | what |
|---|---|
| [`STATUS.md`](STATUS.md) | what is closed, what is open, what only a built unit can tell |
| [`REQUIREMENTS.md`](REQUIREMENTS.md) | what it switches and measures, the power, the phone, the safety |
| [`PRINCIPLE.md`](PRINCIPLE.md), [`calc/`](calc/) | the blocks, how the unit behaves; the sums, as a script, its results in [`calc/out/numbers.md`](calc/out/numbers.md) |
| [`PARTS.md`](PARTS.md) | the parts against the requirements they meet |
| [`BM20E.md`](BM20E.md) | the module: its pads, the pins, the sleep, the port and the radio |
| [`BOARD.md`](BOARD.md) | the board: the schematic as nets, the bill of materials and the footprints |
| [`COMPATIBILITY.md`](COMPATIBILITY.md) | what runs on which system and browser; the networks' gateways |
| [`FRAMES.md`](FRAMES.md) | what goes between the phone's page and the unit, byte by byte |
| [`page/`](page/) | the phone's page: plain HTML and JavaScript using Web Bluetooth, and Web Serial or WebUSB; what it does and how it is tested in its [`README.md`](page/README.md) |
| [`firmware/`](firmware/) | the firmware: the core in C and the module's port; how it is built and tested in its [`README.md`](firmware/README.md) |
| [`WHY.md`](WHY.md) | what was weighed and left, and why |
| [`NAMES.md`](NAMES.md) | the name, and what it comes from |
| [`CONTRIBUTING.md`](CONTRIBUTING.md) | how a change comes in |
| [`tools/check.py`](tools/check.py) | the check: the links hold and the sums are current |

## Open

What is closed, what is open and what only a built unit can tell is in [`STATUS.md`](STATUS.md). No
board is drawn, nothing is built, and the firmware has run on no unit. What is not known is marked
**open** in the pages, and a part whose sheet is not yet read **to read**.

The software under the MIT licence, see [LICENSE](LICENSE); the hardware design, the pages and the
pictures, under the CERN-OHL-P v2, see [LICENSE-HW](LICENSE-HW). Two parts of the BM20E's port are
not the project's alone: the files that the Matter SDK's tools generate, `zap-generated/`, carry
Project CHIP's notice and the Apache License 2.0; the data model, `agni.zap` and `agni.matter` made
from it, is composed from the data models of Nordic's samples, under Nordic's licence, for Nordic's
chips alone (see [`LICENSE-Nordic.txt`](firmware/port/bm20e/LICENSE-Nordic.txt)), and of the Matter
SDK's examples, under the Apache License 2.0.

## Acknowledgements

To the AI assistant Claude (Anthropic), for its great help with this project.

The display's letters are drawn from DejaVu Sans, under Bitstream Vera's licence, DejaVu's changes
in the public domain; the notice goes with the firmware's fonts.

Vive la résistance ! ✊
