<div align="center">

# Status

**Concept 0.9:** the requirements, the principle and the parts are chosen, and the board is
written as nets for drawing; the firmware is written for Fanstel's BM20E and builds; the phone's
page is written and tested on a computer against the firmware; no board is drawn, no unit is
made, and neither the firmware nor the page has run on one.

↑ [NIC-Agni](README.md)

</div>

---

Nothing is built and nothing has run on hardware, and the board is not drawn: its nets, its bill
of materials and its footprints are in [`BOARD.md`](BOARD.md), what runs where in
[`COMPATIBILITY.md`](COMPATIBILITY.md). How the unit works is in [`PRINCIPLE.md`](PRINCIPLE.md);
the firmware builds, and its core is tested on a computer ([`firmware/`](firmware/README.md)), the
phone's page against it ([`page/`](page/README.md)).

## What is closed

- what the unit must do ([`REQUIREMENTS.md`](REQUIREMENTS.md)),
- how it works: the supply, 3.3 V from a buck-boost converter, the coil and its bridge on the cells;
  the processor's day and the open window, the display always showing with its screen, its blink and
  its menu, the sensor, the relay, its bridge and its daily test pulse, heating or cooling on its
  one contact, the five buttons in a cross and their rights, the settings, one byte each, eight
  programs of a day, four fixed and four of one's own by changes to the sun and the moon, a week
  that names one for each day, in its place a week from the Zigbee gateway or from Thread's, with
  its own temperatures, in RAM with a copy of the day, the holiday, the function button's raise, the
  snowflake against frost a mode, the safeguards against tricks, the phone and its password, the
  network, one at a time, what goes over the air, Zigbee's own reports; the cells: their reading, a
  test of load at each start, their states, the sleep when they are empty, the dips, their headroom
  at every pulse against their own values when put in, and a pulse cut before the converter stops;
  one board, the cells at its edge, one lid switch as a changeover, the rail held through a change
  of cells, the terminals covered, a label in the cells' bay; the insulation, a slot of 2 mm and a
  box of ABS; the pins, VCOM from the processor's timer, the clock kept through a change of cells,
  three cases at a start, a factory reset, with the front off too, the sensor's fault, joining a
  network and leaving it, two alarms on a piezo, the clock by DCF77 optional; the flash: the
  program's room, the settings kept always, the logs in rings, both programs written by MCUboot from
  the USB cable; the frames, one transfer, over Bluetooth or the cable, the unit awake while it is
  in ([`PRINCIPLE.md`](PRINCIPLE.md), [`FRAMES.md`](FRAMES.md)),
- its parts: the processor in Fanstel's module BM20E, its antenna, its radio stacks, the converter,
  the polarity guard, the relay, the relay's bridge, the sensor with its membrane, the light sensor,
  the display and its switch, the cells' divider and its switch, the converter's inductor and
  capacitors, the rail's capacitors, the terminals, the buttons, the lid switch, the alarm's piezo
  and its bridge, the USB connector, its diode and its guards against static
  ([`PARTS.md`](PARTS.md)),
- the operating range, −20 to +40 °C, and lithium cells alone below −18 °C
  ([`REQUIREMENTS.md`](REQUIREMENTS.md)),
- the module, Fanstel's BM20E with Nordic's nRF54LM20A: Bluetooth, and Zigbee or Thread with
  Matter, its antenna on a u.FL cable; its pads, its pins, its sleep, its port and its radio
  ([`BM20E.md`](BM20E.md)),
- the firmware: the core in plain C, with the menu, Identify, the setup code as a QR code and On or
  Off to bound devices, and the BM20E's port on Nordic's nRF Connect SDK, two
  programs, Zigbee's and Thread's with Matter, swapped by MCUboot
  ([`firmware/`](firmware/README.md)),
- the sums: the current drawn, switching most, the peak and the relay's coil
  ([`calc/out/numbers.md`](calc/out/numbers.md)).

## What is open

- **the parts still open** in [`PARTS.md`](PARTS.md): the front light, not fitted: the light
  itself, measured on a piece, its resistance and its MOSFET's leakage,
- **the alarm's piezo:** its sound at 6.6 V from peak to peak, its volumes and its tones below
  4.25 kHz, by ear ([`PRINCIPLE.md`](PRINCIPLE.md#the-sensor)),
- **the rail through a change of cells:** whether the converter draws from its output with its
  input gone (a question to TI), and what the rail's capacitors leak at 3.3 V (a question to
  Samsung),
- **the display's switch:** whether RST may go low before the panel's VDD is at ground, against
  6-2 of its sheet (a question to Kyocera); the pin's leakage on the BM20E, which Nordic's
  datasheet does not give, against the 1.5 MΩ that hold its gate off,
- **the lid switch:** whether the pulse of its capacitor wets the gold contacts as the steady 1 mA
  of Omron's sheet does (a question to Omron),
- **the DCF77 receiver:** the module, its pitch, its antenna's place in the box, and the noise
  it meets at 77.5 kHz,
- **the light sensor:** the threshold as it comes, how the brightness rises from it to the dark,
  its window in the box, and how much of the front light's own light reaches it,
- **the maxima:** the processor's currents, which Nordic gives as typical at 25 °C alone
  (datasheet v1.0, 11.2.1), and
  the display's currents at −20 and +40 °C,
- **the cells in the cold:** the lithium cell's resistance at −20 °C against the peak of some 0.13 A
  for 20 ms, the coil, the radio and the front light kept apart, the converter's input limited to
  100 mA; NiMH below 0 °C,
- **the cells' values:** *medium*, *weak*, *least headroom* and *most resistance*, from the first
  units' dips; how early lithium and NiMH cells warn at the unit's draw; how much rarer the radio
  speaks when the cells are weak,
- **the relay's temperatures:** its own range, and the temperature its coil's figures are given at
  (23 °C taken),
- **the test pulse:** whether it is heard, and whether TE's sheet says anything of a pulse the way
  the relay stands,
- **the module's idle current:** Fanstel's 6.39 and 6.94 µA, its state not given, against
  Nordic's 4.3 µA asleep that the sums take ([`BM20E.md`](BM20E.md#open)),
- **the rail's ripple at the module:** Nordic's limit on VDD, not read, against the converter's
  15–40 mV with 22 µF (TI SLVSET3D, figures 8-14, 8-15), which the rail's 72–90 µF lower by an
  amount TI does not give,
- **the radio's most when sending:** Nordic gives 10.9 mA at +8 dBm as typical alone (datasheet
  v1.0, 11.2.1.6), and the sums take it,
- **the network:** how a weekly schedule of more than 10 changes a day comes over several commands,
  which the ZCL leaves unsaid ([`PRINCIPLE.md`](PRINCIPLE.md#the-network)); what the gateway is to
  see of a holiday, for which the ZCL's Thermostat has no attribute; whether ZBOSS polls by
  itself; whether the frame counter lets the unit back on after an unexpected reset; how long one
  wake to the parent takes (10 ms assumed in the sums); the parent's timeout of
  the gateway used; how the gateway's settings are secured; how the gateway takes back a unit silent
  for days after its cells are changed; which address ZBOSS names when a gateway removes the
  unit; whether a Bluetooth listener that listens only part of the time hears the unit's three
  advertisements a minute, and whether the first of the three already carries the values,
- **direct binding** to a radiator valve, an electric heater or a relay: which devices take the
  unit's On and Off, and on Thread which gateways write the binding,
- **the thermometer without the relay:** the cells checked under the radio's load instead of the
  coil's,
- **the relay with fresh cells:** its sheet gives the operative range as class 2 of IEC 61810 and
  offers shorter pulses at higher voltages on request; the coil is held at its rated voltage by PWM,
- **the screen and the menu:** the menus below the main one; the open window's fall and time,
  fixed in the firmware,
- **the settings:** the values marked open in [`PRINCIPLE.md`](PRINCIPLE.md#the-settings),
- **the frames** ([`FRAMES.md`](FRAMES.md)): how long PBKDF2's rounds take on a slow phone; the
  connection's intervals, idle and while frames come, and whether Chrome on Android and Windows
  grants them,
- **the firmware on a unit:** it has run on none; what its port leaves open is in
  [`BM20E.md`](BM20E.md#open),
- **the BM20E:** which antennas its certifications cover, the antenna's gain and the cable's loss,
  and where it is sold in small quantities, asked of Fanstel; the schedule T over Matter, which
  Matter's SDK does not keep; which gateways set the time and write a binding; Matter's
  certification, the unit carrying the test certificates and the test setup code of Nordic's
  thermostat until then; MCUboot's signing key, its own key for debugging in the builds,
- **the phone's page** ([`page/`](page/README.md)): it has spoken to no unit, through no phone's
  Bluetooth and on no cable; where it is served from, and so where the box's QR code leads;
  the cable from an Android phone over WebUSB, tried on no phone,
- **the USB connector:** D1's reverse current at the cells' 3.6 V, measured on the first unit, and
  what reaches VBUS, 6.0 V at most, behind the SMF5.0A in a strike, which neither sheet gives; the
  cable's code and MCUboot's recovery, built and not tried on a unit; the USB regulator's own
  current with no cable,
- **the board and the box,** to be drawn: the board from [`BOARD.md`](BOARD.md), the cells' contacts
  soldered to it, the box's bay put over them (the owner); the FPC connector and the OPT3001 none in
  stock at JLCPCB; the box of ABS with room for the front light's guide; a box closed tight wants
  the sensor at the board's edge behind a membrane.

## Awaiting measurement

What only a built unit can tell:

- how long a reading keeps the processor awake, at what clock, and what it draws,
- the cells' sag at their end while the relay is pulsed, how fast they fall in the cold, and
  whether the cut at 1.8 V comes in time,
- what the cells' divider leaks at the cells' voltage, the sums taking 1 µA for each MOSFET,
- the capacitors' leakage at their voltage, after hours under voltage,
- the processor asleep in a warm room, and on a Zigbee network with ZBOSS,
- what the radio draws sending, and what the converter takes from the cells at the radio's and the
  front light's peaks, against its limit of 100 mA,
- the sensor's place in the box and the offset it needs,
- what the display and the front light draw, the display at −20 and +40 °C too,
- what one wake to the parent draws on a network,
- the insulation, tried at 4 kV,
- the radio's load on the cells at the start's test, and which resistance marks cells as bad.

## What anyone can check

The pages cite their sources, so a reader with the datasheets can check any number, and
`tools/check.py` holds the links and the sums to each other. A wrong number, a misread datasheet or
a broken link goes into [Issues](https://github.com/Project-NIC/NIC-Agni/issues); a question, an
alternative or "we tried that and it failed" into
[Discussions](https://github.com/Project-NIC/NIC-Agni/discussions). How a change comes in is in
[`CONTRIBUTING.md`](CONTRIBUTING.md).
