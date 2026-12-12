<div align="center">

# The principle

**The blocks, what talks to what, how the unit behaves, and the sums.**

↑ [NIC-Agni](README.md)

</div>

---

The blocks and the physics of each; the parts chosen are in [`PARTS.md`](PARTS.md), the sums in
[`calc/out/numbers.md`](calc/out/numbers.md), made by [`calc/budget.py`](calc/budget.py).

## The blocks

| block | what it does | talks to the processor over |
|---|---|---|
| the cells | two AA cells, the only supply | the supply line itself, measured against the processor's reference |
| the polarity guard | a P-channel MOSFET in the plus line; cells put in the wrong way feed nothing | — |
| the processor | in ST's module, with its radio, antenna and crystals; sleeps, reads, decides, drives the display and the radio | — |
| the display | **open:** a segment LCD on the processor's own LCD controller, or a dot display with its own controller | its segment and common lines, or a bus |
| the sensor | an NTC beside a 0.1 % resistor, powered only while it is read | a pin that powers it, an ADC input |
| the relay's bridge | an H-bridge driver for the relay's one coil | two inputs, both timer outputs |
| the relay | a bistable relay, one coil; its contact is the output | the bridge |
| the buttons | the main button; up to six more if fitted: the arrows, Esc, the second button | a pin each, each wakes it |
| the lid switch | pressed by the cells' cover | a pin that wakes it |
| the radio | Bluetooth LE and Zigbee, in the processor, one firmware | — |
| the page | the phone's side: a web page using Web Bluetooth, installed as an app | the radio |
| the gateway | optional: a Zigbee gateway on a local computer, or a Bluetooth listener | the radio |

## The supply

The cells feed the processor straight, through the polarity guard alone: no regulator. Every block
works over the cells' whole range: the processor from 1.71 to 3.6 V; the sensor is read as a ratio
of the supply, so the supply cancels; a segment glass's voltage would be made by the LCD
controller's own step-up; the radio works over the whole range.

- **The processor does not start below some 2.1 V:** its brown-out reset is set to its level BOR1
  in the option bytes. It starts above 2.06–2.14 V and resets below 1.96–2.04 V.
- **The firmware calls the cells empty at 2.1 V under the coil's load:** the voltage is measured
  while the coil is pulsed; the output is switched off while it still can and the cells are shown
  empty. A segment glass's step-up wants a supply above 2.0 V.
- **The relay's pulse is carried by the cells,** not by a capacitor: 20 ms at some 100 mA with a
  drop of 0.1 V would want some 20 mF. A pulse that pulls the cells under the brown-out level must
  not repeat at every start: the check before the first pulse after a start is **open**
  (`STATUS.md`).
- **The processor's own step-down converter is not used:** it would save current only while the
  radio sends, and the unit sleeps almost all the time. In the module it sits with its coil inside;
  the firmware keeps it in bypass (**to read**, ST DS13252).
- **The cells' voltage** is measured against the processor's internal reference, which is
  calibrated in production: no divider.
- **Fresh lithium cells** may stand at the processor's 3.6 V limit: **open** (`STATUS.md`).

## The processor's day

The processor sleeps in **Stop 2**: the RAM kept, the clock running on its 32.768 kHz crystal.

- **Every 10 s** the clock wakes it for some milliseconds: it powers the sensor, reads it, compares
  the temperature with the program and the hysteresis, pulses the relay if the state must change,
  refreshes the watchdog and sleeps again. The reading runs at a low clock in the processor's
  lower voltage range; how fast and how long is tried on a built unit.
- **The radio runs in the phone's window,** and on a network at its own wakes, in the processor's
  upper voltage range, where the radio can run; then the processor goes back to sleep.
- **The independent watchdog** runs in Stop 2 too, at most some 32 s, refreshed at each reading.
- **Asleep the unit draws some 4 µA,** about 6 µA on average with the readings, the phone, the
  relay and the display as assumed in [`calc/budget.py`](calc/budget.py): some 50 mAh a year. On a
  Zigbee network, asking its parent every 7.5 s and awake an assumed 10 ms each time, some 16 µA:
  some 140 mAh a year ([`calc/out/numbers.md`](calc/out/numbers.md)).

## The display

**Open:** a segment glass on the processor's LCD controller, or a dot display with its own
controller, which the menus of the buttons want ([`PARTS.md`](PARTS.md)). Whichever it is, it is
**off** until a button is pressed, and stays on for some seconds.

| what it shows | how |
|---|---|
| the room's temperature | the large digits, three with a point |
| the set temperature | the small digits, three with a point |
| the heating on | a flame |
| the cells low | a cell |
| the phone's window open | the Bluetooth sign, blinking |
| the clock not set | a clock |
| the output switched off by hand | `OFF` in the large digits |
| a fault | `E` and a number, such as `E1` for the sensor |

A segment glass needs some 48 segments; whether the module brings out enough of the LCD controller's
lines is **to read** (ST DS13252 against DS11929). A backlight, where fitted, follows the display
(**open**).

## The sensor

A 10 kΩ NTC (±1 %, B ±1 %) and a 0.1 % resistor make a divider powered from a pin only while it is
read, and read by the ADC as a ratio of the supply. The error, all tolerances at their worst, is
some 0.33 K at 20 °C, 0.26 K as a root sum of squares ([`calc/out/numbers.md`](calc/out/numbers.md));
one offset from the phone takes away what is left. The sensor sits behind the box's vents, away
from the wall and from the board's warm parts, with slots cut in the board around it; the unit
itself draws too little to warm it.

## The relay

- **A bistable relay with one coil:** a pulse one way sets it, a pulse the other way resets it;
  between pulses it draws nothing and keeps its state.
- **The bridge drives the coil both ways** and returns the coil's energy to the cells through its
  own diodes when it stops, so no suppressor is needed. The bridge sleeps by itself when both its
  inputs are low.
- **At the cells' end** the coil still gets some 2.0 V against the 1.65 V that sets it, a margin of
  some 20 % ([`calc/out/numbers.md`](calc/out/numbers.md)).
- **With fresh cells** the bridge is switched by the timer at tens of kHz, so that the coil's
  average stays at its rated 2.2 V (a duty of some 64 % at 3.6 V); the coil's inductance smooths
  the current. Whether a short pulse at the full voltage is allowed instead is asked of the relay's
  maker (**open**).

## The buttons

| the main button | what happens |
|---|---|
| a short press | the display comes on for some seconds |
| a hold of 5–10 s, then let go | the phone's window opens for 2 minutes; the Bluetooth sign shows at 5 s |
| a hold of more than 10 s | **the output off:** `OFF` shows at 10 s; it stays off until it is cancelled from the phone or by another hold of 10 s; the program does not cancel it |

**Up to six more buttons**, each optional on the board: the arrows up, down, left and right, Esc,
and the second button. **What they may do is set from the phone or the gateway:**

| setting | what the buttons may do |
|---|---|
| locked, as it comes | nothing; the main button keeps its own functions above |
| within limits | change the set temperature within a range set beforehand, such as ±2 °C |
| free | everything in the menu; the main button is then also OK and the menu |

The menus follow the display (**open**). Every change of the buttons' rights is kept in the events.

**The second button**, if fitted, does what is set from the phone, such as **+2 °C for 2 hours**
after a hold of 2 s, with its safeguards:

- off as it comes, switched on from the phone;
- a press during a raise adds nothing and lengthens nothing;
- a ceiling the raise cannot pass, and at most a set number of presses a day;
- every press kept in the events with its time.

Any pin wakes the processor from Stop 2, but a pin number has one wake line, shared by the ports, so
no two buttons share a number: one port's pins 0–6 in a row serve (RM0434, the EXTI, **to read**).

## Against the tricks

- **Without power the output is off.** The relay keeps its state, so the unit switches it off
  itself before power is lost:
  - **the lid switch:** the cells' cover presses it; as the cover moves, the relay is reset while
    the cells are still in;
  - **low cells:** at 2.1 V the relay is reset and the cells shown empty.
- **Every start resets the relay first.**
- **Without the clock, the emergency temperature:** after the cells have been out, the unit holds
  one fixed temperature, set beforehand from the phone and kept in the flash, until the clock is
  set again from the phone. Taking the cells out gives nobody more warmth.
- **The events** are kept with their time: the lid opened, the output off by hand, the second
  button, the buttons' rights changed, the network joined or left, the cells low, the clock lost.

The last resort, if the unit itself fails, is the boiler's own: a jumper on its thermostat input.

## The phone

- **A web page using Web Bluetooth,** in Chrome or Edge, installed as an app: after it is installed
  once, it works without the internet; only the data go over the air. A QR code on the box leads to
  the page.
- **The password is never sent:** the unit sends a random number, the page answers with an HMAC of
  it keyed by the password, and the unit checks it. Someone listening hears the program but cannot
  change it. Phones with Bluetooth 4.0 serve; no pairing is needed.
- **Wrong tries lock the window** for a while.
- The page's frames are designed, shown byte by byte and agreed before any code (**open**).

## The network

- **One firmware** carries Bluetooth LE and a Zigbee end device: ST's stack BLE_Zigbee_RFD, in its
  dynamic or static concurrent mode; on the module's 1 MB it starts at 0x0808C000 or 0x0808E000,
  which leaves 560 or 568 kB for the program (ST, STM32WB5x Copro Wireless Binaries, release notes,
  V1.25.0). Which mode is **open**.
- **A unit joined to no network** keeps its radio to the phone's window and draws as before.
- **On a Zigbee network the unit is a sleepy end device:** its radio is off between its own wakes;
  at a set interval it asks its parent, a mains-powered device of the network, for messages. A
  parent holds a message some 7.68 s (Silicon Labs, Zigbee, End Devices and Polling), so a unit that
  should answer within seconds asks every few seconds, and a unit that only reports asks at its
  reports' interval. A parent drops a child silent for too long; the timeout of the gateway used is
  **open**.

**The reports**, set from the phone or the gateway:

| rule | when the unit speaks |
|---|---|
| a threshold | at once when the temperature crosses a set level, such as 10 °C, and again when it comes back |
| a step | when the temperature changes by a set step |
| alive | otherwise once in a set time, such as an hour, with the temperature and the cells |

The gateway notices a missing *alive*: empty cells or a dead unit.

- **A Bluetooth listener**, beside Zigbee or instead of it: the unit sends its reports in
  advertisements, which any listener hears without a connection; the format BTHome v2 is a candidate
  (**to read**). For settings back, the unit listens a moment after its advertisement.
- **Joining a network** is started only at the unit; how is **open**, and so is how the gateway's
  settings are secured.
- **The thermometer:** the output locked from the phone; the relay may be left unfitted. The cells
  are then checked under the radio's load instead of the coil's (**open**).
- **Direct binding** to a radiator valve or a relay, without the gateway, depends on the valve
  (**open**).
