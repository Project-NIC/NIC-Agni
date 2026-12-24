<div align="center">

# The requirements

**What it switches, what it measures, the power, the phone, the safety.**

↑ [NIC-Agni](README.md)

</div>

---

Ranges and orders of magnitude. What is not known is marked **open** and is not filled in by
guess.

## The use

- A room thermostat for a workshop or an office, where people would change the setting if they
  could. At home it is set at its own buttons, without a phone; in a workshop its buttons are locked
  once from the phone, and nothing outside the box unlocks them.
- It is set once and then left for months; a change is rare.
- The same unit for many rooms at once, in a hotel or a factory: set from one local computer over a
  Zigbee network, with no cloud; and, its output locked, as a thermometer that only reports.
- It switches a boiler's input for a room thermostat. Such inputs are of two kinds: a low voltage
  on newer boilers, and **230 VAC at 1–2 A** on the common ones; the contact serves both. Set to
  cooling, the same contact switches the input of an air conditioner or a heat pump for a room
  thermostat.

## What it switches

| what | range |
|---|---|
| the contact | a changeover, NO / COM / NC, free of the unit's own circuit |
| voltage and current | up to 230 VAC, 1–2 A; low voltages too |
| without power | **off**: a unit without its cells, or with empty ones, leaves the boiler off |

## What it measures

| quantity | range | accuracy |
|---|---|---|
| the room's temperature | −20 to +40 °C | some ±0.3 K without calibration; one offset set from the phone |
| the room's humidity | as the sensor gives it | shown, and reported to the phone and the network; it switches nothing |
| how often | a reading every 10 s | a room changes over minutes; an open window, in a small room some 2 °C in one |
| the cells' voltage | 1.8–3.6 V | enough to call them empty in time |

The unit works from **−20 to +40 °C**: an unheated hall in winter, a hot room in summer. A colder
place is not designed for: the builder adapts the unit on site.

## The power

- **Two AA cells:** alkaline, lithium (Li-FeS2) or rechargeable NiMH; cells that can be bought
  anywhere.
- **At least two years** on one set of alkaline cells and **at least three** on lithium ones, on
  a network too.
- The cells are called empty at some **1.05 V a cell** (2.1 V the pair) under the relay's load;
  the unit then sleeps, drawing little, until they are changed. NiMH cells left in are still drawn
  down to where the converter stops, 0.81–0.84 V a cell.
- **The cells' state,** strong, medium, weak, empty or bad, shown in the bar and sent over the air;
  judged at every pulse of the coil against what the cells held under it when put in, whatever
  their kind; weak, empty and bad hold until the cells are changed, a restart too.
  Bad are cells that fail a test of load at the start, as cells sold old, frozen or poor do,
  though a meter shows them well.
- **Below −18 °C only lithium cells:** alkaline ones are made for −18 °C and up, lithium ones for
  −40 °C and up; NiMH in the cold is **open**.
- **A USB cable runs the unit,** its cells in or not, on a USB-C behind the cells' cover; nothing
  from it flows into the cells.
- **A new firmware at home,** over that cable alone, from the page on a computer or a phone; the
  first one by a programmer on pads inside.

## What a person sees and presses

- **A display that always shows** the room's temperature and humidity, the date and the time, and
  a bar of symbols; the set temperature at a press of an arrow; and the menus where the buttons are
  allowed. Readable in daylight without light of its own; a front light may be fitted, lit at each
  press or only in a dark room, its brightness set.
- **The programs, as common thermostats have them:** eight of a day, four fixed and four of one's
  own, each up to 8 changes on half hours, to the sun or to the moon, and a week that names one of
  them for each day; in the week's place one from the Zigbee gateway, with its own times and
  temperatures; the sun at 21 °C and the moon at 17 °C as it comes; the mode holds the program, the
  sun, the moon, or the snowflake against frost. A holiday holds a temperature of its own, 12 °C as
  it comes, for a number of days, and then the program runs again by itself. The hysteresis is set
  to the heating, ±0.1 to ±5 °C.
- **A factory reset:** from the menu where the buttons are free, from the phone, or by a button
  behind the cells' cover, which works with the front off; it clears the program, the settings and
  the password, and takes the unit off its network.
- **A sensor that fails stops the output:** the last reading holds for a moment and the fault
  shows; with no reading the output is off, as on common thermostats.
- **Two alarms,** each with its days of the week and its time, rung by a piezo; for both a sound
  of eight, a volume of four or rising, the front light blinking, lit or dark while they ring, and
  a snooze.
- **The clock by radio, optional:** a DCF77 receiver may be fitted, switched on in the menu.
- **Five buttons in a cross:** Menu in the middle, larger, with the on/off sign; a short press opens
  the menu where the buttons are allowed, a hold opens the phone's window, a long hold switches the
  output off, against frost still heating where so set. Around it, if fitted, up and down, Esc on
  the left and OK on the right, each meaning the same in every menu. Any press lights the front
  light, where fitted, for some seconds, as it is set.
- **A sixth, the function button, if fitted,** switched on in the menu or from the phone: the set
  temperature higher for some hours, by an amount and for a time set beforehand, 2 °C for 2 hours as
  it comes.
- **What the buttons may do:** everything in the menu, the week's program too, as it comes; the set
  temperature within a range set beforehand; or nothing. Only the phone or the gateway locks, limits
  or unlocks them. Menu keeps its two holds.
- **A blink of the display,** switched on in the menu: once a minute, so that a person at work sees
  that the unit lives.
- **An open window:** a fast fall of the temperature stops the heating for a while, where it is
  switched on.
- **No code:** no code at the unit unlocks the buttons; once they are locked, nothing outside the
  box changes the program: the reset button behind the cells' cover, which clears everything, is the
  one way inside it; the USB connector beside it takes only a firmware signed by the unit's maker,
  which keeps the settings.

## The phone

- Set up over Bluetooth LE from a page in Chrome or Edge, installed as an app so that it works
  without the internet.
- Phones with Android 6 or newer; Windows and macOS with Chrome or Edge; Linux with Chrome's
  experimental features on.
- What is set: the clock and its time zone, the week's program, the sun's, the moon's and the
  snowflake's temperatures, the hysteresis, the sensor's offset, the buttons and what they may do,
  the network, the password (the whole table, and what the unit's own buttons may set, in
  [`PRINCIPLE.md`](PRINCIPLE.md#the-settings)); what is read: the state, the temperature and the
  humidity, the cells, the events.

## The network

- **Optional:** a Zigbee 3.0 network with its gateway on a local computer, with no cloud; or a
  Bluetooth listener that reads the unit's reports; or Thread with Matter; one at a time, never
  two. The phone reaches the unit over Bluetooth while it stays on its network; a unit joined to no
  network does not use them and draws as before.
- **The reports:** Zigbee's own, as the gateway sets them for each value: the shortest and the
  longest time between two and the change that sends one; the temperature, the humidity and the
  cells; the gateway notices a unit gone silent.
- **The settings from the gateway** are those the table marks so
  ([`PRINCIPLE.md`](PRINCIPLE.md#the-settings)): the clock, what runs in the program's mode, the
  snowflake's temperature, the limits and the buttons' rights among them; the mode, the hysteresis,
  the sun's and the moon's temperatures, the week and the programs P5 to P8, the holiday, the
  alarms, the display and the network are set only at the unit and from the phone. The gateway's own
  program is Z, on Thread T; its writes reach the unit when it next asks its parent in the network.
- **Direct binding** to a radiator valve, an electric heater or a relay, without the gateway: it
  depends on the device, **open**; it would come in the firmware.

## The safety

- **A password** of at least 8 characters, never sent over the air; a few wrong tries lock the
  window for a while.
- **The window is opened only by the button** at the unit, and closes by itself, also when the page
  is left open: a unit played with must not empty its cells.
- **Joining a network** is started only at the unit; how the gateway's settings are secured is
  **open**. The network changed or set to none, or a factory reset, takes the unit off it.
- **Every event is kept with its time:** the box opened, the output switched off by hand, the
  function button pressed, the buttons' rights changed, the network joined or left, the cells low.
- **The unit cannot be left on by a trick:** taking the cells out, opening the box or starting
  again leaves the output off. Run by the USB cable alone, its cells out or dead, it has nothing
  left to switch off with as the cable is pulled: what it heats then stays on until the unit has
  power again.

## The housing

A solid box of ABS, its wall 1 mm at least, screwed to the wall with security screws; the cells
inside it. Its drawing is **open**.
If it is closed tight, printed in one piece with soft buttons and its glass glued or on a gasket:

- the sensor reaches the room's air through an opening with a membrane that keeps dust and water
  out; which membrane is **open**;
- the boiler's wires come in through a gland, and the lid switch watches the front, which opens by
  its screws.

## The insulation

The contact may carry 230 VAC while a person changes the cells: the insulation between the contact
and everything else is no weaker than the relay's own, 3.2 mm in air and 4 mm along a surface,
which TE tries at 4000 Vrms (TE PE bistable, Rev. 0717). How the board and the box keep it is in
[`PRINCIPLE.md`](PRINCIPLE.md#the-board); the first unit is tried at 4 kV.
