<div align="center">

<img src="pictures/NIC-Agni.jpg" width="600" alt="Agni"/>

★ N.I.C. ★

# NIC-Agni

**English** · [Čeština](README.cs.md) · [Русский](README.ru.md)

**A room thermostat that nobody fiddles with** — a small box on the wall, on two AA cells for
years, set from a phone with a password and otherwise left alone. No keypad, no code to find on the
internet.

[![License: MIT](https://img.shields.io/badge/License-MIT-red.svg)](https://opensource.org/licenses/MIT)
[![License: CERN-OHL-P v2](https://img.shields.io/badge/License-CERN--OHL--P%20v2-red.svg)](https://ohwr.org/cern_ohl_p_v2.txt)
![Version: 0.1 — concept](https://img.shields.io/badge/version-0.1%20concept-blue.svg)

</div>

> ⚠️ **Concept 0.1:** the requirements, the principle and the parts are chosen; no board is drawn,
> no firmware and no page are written, nothing is built.

## What it is

**What it does.** It keeps a room at the temperature of a week's program by switching a boiler's
input for a room thermostat. It is set over Bluetooth from a phone, with a password, and between
settings nothing at the unit changes the program.

**For whom.** Anyone who looks after the heating of a workshop or an office where people would
change the setting if they could.

**How we know it works.**
- The room follows the program, and the temperature read agrees with a reference thermometer
  within some ±0.3 K, or after one offset.
- Pressing, opening the box or taking the cells out never leaves the heating on.
- One set of AA cells lasts for years.

**What it is not.** It is no smart-home hub and needs no network or cloud. It controls one output.

## The parts

| part | what it is |
|---|---|
| **the unit** | the box on the wall: the processor with its radio, a segment display, the sensor, a bistable relay with a changeover contact up to 230 VAC, one button and a second one if fitted |
| **the page** | a web page in the phone's Chrome or Edge, installed as an app, which sets the unit over Bluetooth LE |

## How it works

The processor sleeps almost all the time and wakes every 10 s to read an NTC beside a 0.1 %
resistor, compare the temperature with the program and pulse the relay if it must. It runs
straight from the two cells, with no regulator; its own brown-out reset stops it where the cells
end. The relay is bistable, so it draws nothing between pulses; a small bridge driver turns its one
coil both ways. The display stays dark until the button is pressed. Holding the button opens the
phone's window for two minutes; the page proves the password with an HMAC of a random number, so
the password never goes over the air. A long hold switches the output off for an emergency. The box
cannot be used for a trick: opening the cells' cover, low cells or a new start leave the output
off, and after the cells have been out the unit holds an emergency temperature until the clock is
set again. Every such event is kept with its time.

## Where to find what

The pages are in English.

| page | what |
|---|---|
| [`STATUS.md`](STATUS.md) | what is closed, what is open, what only a built unit can tell |
| [`REQUIREMENTS.md`](REQUIREMENTS.md) | what it switches and measures, the power, the phone, the safety |
| [`PRINCIPLE.md`](PRINCIPLE.md), [`calc/`](calc/) | the blocks, how the unit behaves; the sums, as a script, its results in [`calc/out/numbers.md`](calc/out/numbers.md) |
| [`PARTS.md`](PARTS.md) | the parts against the requirements they meet |
| [`WHY.md`](WHY.md) | what was weighed and left, and why |
| [`NAMES.md`](NAMES.md) | the name, and what it comes from |
| [`CONTRIBUTING.md`](CONTRIBUTING.md) | how a change comes in |
| [`tools/check.py`](tools/check.py) | the check: the links hold and the sums are current |

## Open

What is closed, what is open and what only a built unit can tell is in [`STATUS.md`](STATUS.md). No
board is drawn and nothing is built. What is not known is marked **open** in the pages, and a part
whose sheet is not yet read **to read**.

The software under the MIT licence, see [LICENSE](LICENSE); the hardware design, the pages and the
pictures, under the CERN-OHL-P v2, see [LICENSE-HW](LICENSE-HW).

## Acknowledgements

To the AI assistant Claude (Anthropic), for its great help with this project.

Vive la résistance ! ✊
