<div align="center">

# The principle

**The blocks, what talks to what, how the unit behaves, and the sums.**

↑ [NIC-Agni](README.md)

</div>

---

The blocks and the physics of each; the parts chosen are in [`PARTS.md`](PARTS.md), the sums in
[`calc/out/numbers.md`](calc/out/numbers.md), made by [`calc/budget.py`](calc/budget.py). The
processor is Nordic's nRF54LM20A in Fanstel's module BM20E: the module, its pins, its sleep, its
port and its radio are in [`BM20E.md`](BM20E.md), the firmware in [`firmware/`](firmware/README.md).
Nordic's sheet is the nRF54LM20A/B Datasheet v1.0 (4539_001).

## The blocks

| block | what it does | talks to the processor over |
|---|---|---|
| the cells | two AA cells, the supply; while a USB cable is in, USB's 5 V in their place | an analog input, through a divider that a pin switches on for the reading |
| the polarity guard | a P-channel MOSFET in the plus line; cells put in the wrong way feed nothing; USB's 5 V on its gate shuts it, so that nothing flows into the cells | — |
| the converter | a buck-boost converter, 3.3 V from the cells or from USB for the processor, the sensor and the display | — |
| the USB connector | a USB-C behind the cells' cover, USB 2.0 alone: the phone's window and a new firmware from a browser with Web Serial or WebUSB, and 5 V that runs the unit, its cells in or not | the module's two USB lines; the cable known by its 5 V |
| the programmer's pads | Tag-Connect's TC2030-NL, pads alone: the first firmware, by a programmer | SWD and the reset |
| the processor | Nordic's nRF54LM20A in Fanstel's module BM20E, with its radio, its crystals and a connector for its antenna; sleeps, reads, decides, drives the display and the radio | — |
| the display | a memory LCD of 240 × 300 dots, lying wide, always showing; its supply switched by a MOSFET | SPI; a line that blanks it; VCOM, a square wave of 1 Hz; a pin on the MOSFET |
| the front light | optional, not fitted: a light guide over the display, on a connector of two pins, through resistors in parallel, switched by a MOSFET | a timer's PWM on the MOSFET, its duty from the brightness set and the room's light; a pin that finds its resistance fitted |
| the sensor | the room's temperature and humidity in one part, powered only while it is read | a pin that powers it, I²C |
| the light sensor | the room's light, beside the front light, fitted with it; powered with the sensor | the sensor's pin, I²C |
| the relay's bridge | an H-bridge driver for the relay's one coil, fed from the cells | two inputs, both outputs of a PWM, PWM20 |
| the relay | a bistable relay, one coil; its contact is the output | the bridge |
| the buttons | five in a cross: Menu in the middle, up and down, Esc on the left, OK on the right, the four around Menu fitted together or not at all; a sixth, the function button, if fitted | a pin each, each wakes it |
| the lid switch | a lever microswitch, a changeover: to 3.3 V while the front, the cells' cover, is on; to ground as it comes off | a pin that wakes it |
| the reset button | behind the cells' cover: held, a factory reset | a pin that wakes it |
| the DCF77 receiver | optional, not fitted: a module with its antenna, the time by radio | a pin to its PON; its pulses to a pin that wakes it |
| the alarm's piezo | a passive piezo buzzer, driven both ways by a bridge of its own, a second DRV8210, from 3.3 V | the bridge's two inputs, from two outputs of a PWM, PWM22's channels 0 and 1 |
| the radio | Bluetooth LE with Zigbee, or with Thread and Matter, in the processor: two programs, one running | — |
| the page | the phone's side: a web page using Web Bluetooth, or Web Serial or WebUSB on the USB cable, installed as an app | the radio, the USB cable |
| the gateway | optional: a Zigbee gateway on a local computer, a Matter controller with a Thread border router, or a Bluetooth listener | the radio |

## The supply

The cells feed a buck-boost converter through the polarity guard; it makes **3.3 V** for the
processor, the sensor and the display. The relay's coil and its bridge are fed from the cells
straight. A USB cable takes the cells' place, with them in or out (below).

- **Why 3.3 V:** the display wants 3.0–3.6 V and reads a high above 0.75 of its supply (Kyocera
  TQ3C-8EAF0-E1YCA08-00, 6-1); with the processor on the same rail, the lines between them want no
  translator. The sensor works from 1.08 to 3.6 V (SHT4x datasheet V7.3).
- **The converter** takes 1.8 to 5.5 V, so fresh lithium cells are no matter. It starts above
  1.73–1.77 V and stops 90–110 mV lower, at 1.62–1.68 V; it draws at most 1 µA itself (TI
  TPS63900, SLVSET3D, 6.5).
- **USB runs the unit, its cells in or not:** a diode, D1, takes USB's 5 V onto the cells' line
  behind the polarity guard, where the converter and the relay's bridge are fed. USB gives 5.5 V at
  most (USB 2.0, its ECN *VBUS Max Limit*); the converter takes 5.5 V and the bridge 11 V
  ([`PARTS.md`](PARTS.md)). USB's 5 V goes to the guard's gate too, which R1, 10 kΩ, holds at
  ground in place of a wire: with the cable in, the gate stands above the source by D1's drop, so
  the guard is off and its body diode reversed, and nothing flows into the cells but the guard's
  leakage, at most 1 µA; without it the gate is at ground as before, and R1 carries nothing. Once
  the cable is out, the gate falls through R1, with the 4.7 µF at the processor's VBUS (below) in
  some 0.15 s, the guard's body diode carrying the unit meanwhile. D1 is a silicon rectifier, MDD's
  M7, the 1N4007 in SMA: its drop, 1.1 V at most at 1 A and some 0.9 V at the 0.25 A of the
  converter and the coil together, leaves 3.65 V at the least on the line from a port's 4.75 V (USB
  2.0, table 7-7; MDD's M1–M7 sheet, Rev 2025A5, the table and figure 3). While the cable is out
  the cells stand reversed across D1, and its reverse current flows through R1 to ground all the
  time: typically under 0.1 µA at 25 °C and under 0.5 µA at 75 °C from 50 V up (figure 2), at most
  5 µA at its 1000 V and 25 °C (the table); at the cells' 3.6 V not given, measured on the first
  unit. The line's three capacitors of 22 µF charge through D1 as the cable goes in, where USB 2.0
  lets a device show 10 µF without limiting the rush (7.2.4.1): what a port makes of it is
  **open**, tried on the first unit. The processor's VBUS is fed through 2.2 Ω with 4.7 µF to
  ground, as Nordic's reference circuit has it (its datasheet v1.0, figure 189, table 88). Two
  5.1 kΩ on CC1 and CC2 make the unit a sink, so that a cable with USB-C at both ends gives its 5 V
  (USB Type-C specification, Rd); the unit asks for no more. Against static, as Nordic asks for a
  connector that may meet it (its datasheet v1.0, the reference circuitry): Hongjiacheng's H5VUT2U
  on D+ and D−, 0.6 pF a line, standing off 5.0 V against the lines' 3.6 V at most (its sheet,
  ESD-NOV.2023-A1); and its SMF5.0A from VBUS to ground, standing off 5 V and breaking down at
  6.4–7 V, above USB's 5.5 V, clamping 9.2 V at 21.7 A (Hongjiacheng's SMF sheet, Rev 2.2). Its
  400 µA at 5 V (the same sheet) are USB's, drawn only with the cable in; without it nothing stands
  across it. What reaches the processor's VBUS, 6.0 V at most (table 93), and the converter in a
  strike is not given.
- **The firmware knows the cable** by its 5 V, through the processor's USB regulator
  ([`BM20E.md`](BM20E.md#the-port)): while it is in, the cells are not judged, weak, empty and bad
  not holding, and their test comes again half a second after it goes, the guard conducting by
  then, where the front is on; the coil's PWM takes its share from the line the divider reads,
  USB's 5 V less D1's drop, as it takes it from the cells without the cable. The phone's window is
  on the cable while it is in ([The phone](#the-phone)).
- **With the cable in the unit stays awake, the front off too,** as the cable lies behind the
  cells' cover: its relay reset and its display off as with the front off, but the cable's window
  and the reset button served. The cable wakes the processor from System OFF, as a start (Nordic's
  datasheet v1.0, 5.2), and the unit sleeps again once it is out with the front off.
- **The cells are called empty at 2.1 V under the coil's load,** which the coil wants, not the
  converter ([The cells](#the-cells)).
- **The relay's pulse is carried by the cells,** not by a capacitor: 20 ms at some 100 mA with a
  drop of 0.1 V would want some 20 mF. A pulse is cut before it pulls the cells under the
  converter's lockout ([The cells](#the-cells)), so no pulse, a start's first either, restarts the
  unit.
- **The rail holds through a change of cells:** two capacitors of 100 µF on 3.3 V
  ([`PARTS.md`](PARTS.md)), some 45 µF each after DC bias at 3.3 V and 36 µF with their tolerance
  (Samsung CL31A107MQHNNN), keep the processor asleep while the cells are out, as the front off puts
  it ([The board](#the-board)): in System OFF with its clock, 1.0 µA typical with no maximum given
  (Nordic's datasheet v1.0, 11.2.1.1), and the display's and the front light's MOSFETs off at 1 µA
  at most each, some 3 µA, so some 38 s from 3.3 V down to 1.7 V, the least it runs at (table 91),
  and some 48 s at their typical capacitance ([the
  sums](calc/out/numbers.md#the-clock-through-a-change-of-cells)). A change that quick keeps the
  clock; a slower one loses it, and the time comes from the gateway, the phone or DCF77
  ([`BM20E.md`](BM20E.md#the-port)). The converter takes any capacitance at its output (SLVSET3D
  8.2.2.3); whether it draws from its output while its input is gone is **open**, a question to TI.
  The capacitors' leakage is not in the sums: Samsung guarantees only 50 MΩ·µF, at the rated 6.3 V
  after 60–120 s ([`WHY.md`](WHY.md#the-supply)), which would be some 13 µA for the two at 3.3 V, as
  much as the unit draws asleep; the current at 1 min is mostly absorption current, which falls 12
  to 90 times by 1 h (Teverovsky, IEEE CPMT 2014, NASA NTRS 20140017067, VI and VII). What they leak
  at 3.3 V is **open**, a question to Samsung. Nothing else of the rail feeds the cells' side once
  they are out: the relay's bridge's inputs take up to 5.75 V whatever its VM is (SLVSFY8B 7.1) and
  are low asleep; the cells' divider is off, and on it gives its pin half the cells at most; the
  N-channel MOSFET at its gate takes the pin on its gate alone.
- **The peak:** the coil, the radio sending and the front light are kept apart, so the cells see
  the largest of three. On the converter, the processor running with the radio sending at +8 dBm,
  10.9 mA typical and no maximum given (Nordic's datasheet v1.0, 11.2.1.6), or with the front
  light, and the sensor and the display at their most, take some 23 mA of the rail at most; from
  the cells some 42 mA at 2.1 V and 55 mA at 1.62 V, the lowest input the converter runs at. Its
  input is limited to 100 mA, typical alone, no tolerance given (SLVSET3D 6.5, 7.3.4), which also
  keeps the cells from a rush at start; the radio and the light at once would take some 81 mA at
  1.62 V, too near it. The alarm ringing, the piezo and its bridge at their most, is not kept apart
  from the radio; while the piezo sounds the light gives 10 % at most
  ([The settings](#the-settings)), so with the processor some 21 mA of the rail, and with the radio
  at once some 58 mA at 2.1 V and 75 mA at 1.62 V. The light's pulse at 10 %, 20 mA for 0.1 ms each
  millisecond, the rail's capacitors carry with a dip of some 0.03 V; TI does not say over what
  time the input limit averages. A coil pulse at −20 °C with the processor awake draws some 0.14 A
  for 20 ms from the cells straight, 0.13 A of it the coil's, from 2.3 V up. All at once would be
  some 0.19 A ([`calc/out/numbers.md`](calc/out/numbers.md)). What the cells' resistance makes of
  it at −20 °C is **open**: the lithium cell's sheet gives 120–240 mΩ at 21 °C alone (Energizer
  L91GL0618).
- **The processor's own step-down converter, on:** Nordic gives its currents with it on (table 90);
  Fanstel puts the inductors it wants inside the module and leaves it to the firmware to turn it
  on (BM20C Product Specifications v1.00, *Power Consumption*), and the nRF54LM20 DK's board files,
  which the port builds on, turn it on. In the same section Fanstel gives the BM20E's idle current
  as 6.39 and 6.94 µA, measured on two pieces, without the state it means, against Nordic's 4.3 µA
  asleep that the sums take: which state that is, is **open**.
- **The rail's ripple at the module:** what Nordic allows on VDD for the radio is **not read**.
  TI's curves give the converter some 15 mV with the cells at 2.0 V and some 40 mV at 3.3 V, with
  22 µF at its output (SLVSET3D, figures 8-14 and 8-15); the rail's 72–90 µF lower it, how far TI
  does not give, and its frequency neither. Fanstel wants the supply free of ripple, and for a
  noisy one a ferrite in series and 47 µF or more straight at the module (*Design Notes*, 2): the
  rail's capacitors stand at the module.

## The cells

What the unit knows of its cells and what it does with it: two limits set by the hardware, and
above them the cells' headroom under the coil, judged at every pulse against what they had when
put in, whatever their kind.

- **The voltage is read through a divider switched on for the reading:** fresh lithium cells stand
  at some 3.6 V, above the processor's 3.3 V, so no pin sees them straight. A P-channel MOSFET on
  the cells' line behind the polarity guard feeds a divider of 10 kΩ and 10 kΩ to an analog input;
  its gate is held off by 100 kΩ to that line and pulled low by an N-channel MOSFET, which a pin
  drives and 100 kΩ to ground holds off. The input sees half the cells' voltage, at most some
  1.8 V, with the guard's drop, 17 mV at most at the coil's peak ([`PARTS.md`](PARTS.md)); with a
  USB cable in, half USB's line, 2.75 V at most; and nothing while the divider is off.
- **When:** at every reading, every 10 s, at rest; through every coil pulse, under load; and under
  the radio's load at each start (below). A reading takes 256 samples of 14 bits, which the SAADC
  averages: a step of some 0.3 mV at the cells, and less of the converter's noise. The accuracy
  stays that of the resistors, 1 % each, and of the SAADC's gain, ±1.2 %, its offset calibrated at
  each start (Nordic's datasheet v1.0, 11.18.1; [`BM20E.md`](BM20E.md#the-port)).
- **What it costs:** the divider is on some 1.5 ms a reading, some 1 560 nC with the gates and the
  SAADC: some 160 nA at a reading every 10 s. Its two 10 kΩ give the SAADC a source of 5 kΩ. For
  one of up to 10 kΩ Nordic asks 3 µs of acquisition in one table (8.18.8, table 56) and 0.5 µs in
  another (11.18.1); the firmware gives each sample 3 µs. Off, the two MOSFETs leak at most 1 µA
  each, a figure given at 24 V and at 30 V alone (Hongjiacheng HL3401A Rev 2.0, AOS AO3400A Rev
  3.1), and the sums take it ([`calc/out/numbers.md`](calc/out/numbers.md)).

**The two limits set by the hardware:**

- **Empty at 2.1 V under the coil's load:** below it the coil loses its margin
  ([The relay](#the-relay)). The relay is reset while it still can, and the cells are shown empty.
  The load is met at every pulse, a test pulse each day included, so empty cells are found within
  a day even when the heating does not switch.
- **A pulse is cut at 1.8 V:** through every pulse the SAADC samples the cells, and the processor
  ends the pulse at the first sample at 1.8 V or below, 0.12 V above the highest input the
  converter stops at, 1.68 V (SLVSET3D 6.5), so the converter runs through every pulse; were it to
  stop, the rail's capacitors at their least, 86 µF, would still hold the processor awake some
  46 ms, longer than the pulse ([`calc/out/numbers.md`](calc/out/numbers.md)). A cut pulse counts
  the cells as empty. A cut switching leaves the relay's state unknown; a cut test pulse leaves it
  as it was. The relay is then reset by a new pulse once a minute until one is whole, unless a test
  pulse found it reset already.

**The test at each start,** before the relay is touched: cells sold old, frozen or poor read well
on a meter, without a load, and fail under one. The test finds them by their resistance:

- **At rest, then under a light load,** the radio sending: some 21 mA from the cells, worked out
  from 10.9 mA at the rail at +8 dBm and the processor's 2.4 mA, typical (Nordic's datasheet v1.0,
  11.2.1.6, 11.2.1.4), through the converter at some 85 % from 2.4 V; the carrier it wants is
  **open** on this processor ([`BM20E.md`](BM20E.md#open)). If the cells fall to 2.1 V they are bad.
- **Then under the coil,** some 100 mA, in the start's reset pulse, watched and cut as every pulse.
  Bad cells get it too, as the relay may stand set from before the start.
- **From the two dips follows the cells' resistance,** roughly: the radio's current is typical
  alone, the coil's resistance ±10 %. Above *most resistance* the cells are bad, whatever their
  voltage at rest: two cells at 3.2 V that fall to 2.5 V under the coil have several ohms, against
  0.3–0.6 Ω for two fresh alkaline cells (Energizer EBC-1102Q), 0.24–0.48 Ω for two lithium cells
  at 21 °C (L91GL0618) and some 0.05 Ω for two NiMH cells at 1 kHz (Panasonic BK-3MCDE).
- **Cells that pass** are judged by their headroom (below); fresh cells of any kind pass.
- **Cells put in cold** show more resistance until they warm; opening the cover again repeats the
  test.

**The states:** strong, medium and weak from the cells' headroom (below), empty from the limits
above, bad from the test at the start.

| state | when | the bar | what the unit does |
|---|---|---|---|
| strong | the headroom within the values | nothing | everything |
| medium | the headroom below *medium* of what the cells had when put in | a cell, half | everything |
| weak | the headroom below *weak* of what they had when put in, or below *least headroom* | a cell, empty | it saves: no front light and no blink; rarer wakes and reports of the radio are **open**, how much too; the phone's window stays, and the heating goes on |
| empty | 2.1 V under the coil's load, or a pulse cut | a cell, crossed | the relay reset, the output off; then it sleeps until the cover is opened (below) |
| bad | at a start, 2.1 V under the radio's load, or a resistance above *most resistance* | a cell with an exclamation mark | the relay reset, the output off; then it sleeps until the cover is opened, as when empty |

- **Strong and medium follow the headroom,** up and down; **weak, empty and bad hold** until the
  cells' cover is opened, which the lid switch tells, and through a restart (below).
- **When the cells are empty or bad,** once a pulse has reset the relay whole, the processor writes
  the event, sends one last report, which says so and that the unit sleeps until they are changed
  ([The network](#the-network)), clears the screen, switches the display off
  ([The display](#the-display)) and sleeps in System OFF, woken by the lid switch alone: no
  readings, no radio, no pulses, and the watchdog stopped (8.29.2). The rail then draws some 3 µA:
  the processor's 1.0 µA typical with its clock, no maximum given (11.2.1.1), and the two MOSFETs,
  the front light's and the display's, off at 1 µA at most each, given at 30 V and at 24 V alone
  ([`BM20E.md`](BM20E.md#the-sleep)). The converter's lockout, at 1.62–1.68 V (SLVSET3D 6.5), ends
  the drain; should the cells recover and the converter start again, the start finds the state in
  the events' log (below) and sleeps again.
- **Over the air** go the state and the voltage at rest, in the reports and at once when the state
  changes. BTHome carries the voltage as its voltage and the state as its battery, normal or low
  ([The network](#the-network)); Zigbee's Power Configuration carries the voltage, the state as its
  alarm, and a per cent in the steps of the display's cell ([The network](#the-network)).

**The cells' own values,** taken when they are put in:

- **The start's test leaves them:** the voltage at rest, the voltage under the coil and the
  resistance, with the temperature. They go into the events' log as one line, so a restart takes
  them back. The cover opened, the cells may have been changed: putting it back repeats the test
  and takes new values, whichever cells are in.
- **Whatever the pulse:** the start's reset or a switching, the coil's load is the same.

**The dips,** kept in the RAM, which the processor's sleep keeps:

- **Every pulse leaves a dip,** but for the reset as the cover opens, after which the cells may be
  others: the lowest voltage under the coil, then the voltage the cells recover to once it holds or
  falls only slowly, with the temperature and the time.
- **The cells' resistance** follows from a dip, the swing over the coil's current; the coil's
  resistance, ±10 %, and its temperature make it rough.
- **The last 32 are kept,** some 10 B each, shown in the menu's information and on the phone
  beside the cells' own values, so their voltage and their resistance are seen moving since they
  were put in. They are never written to the flash; a change of cells clears them, as the front
  off puts the processor in System OFF, which keeps no RAM.

**What outlives a restart:**

- **The boot log,** as NIC-SDK's
  [`BOOTLOG.md`](https://github.com/Project-NIC/NIC-SDK/blob/main/BOOTLOG.md) has it: each start
  leaves a record of 64 B, the last 64 kept in the flash, with the reset's cause, the cells' voltage
  at the start and the temperature, each step of the start and how the run ended. A restart at low
  cells shows as one on the phone; a fault restarts the unit, and the next start writes where it
  fell ([`BM20E.md`](BM20E.md#the-port)).
- **The cells' events,** weak, empty, bad and a cut pulse, go into the events' log with the last
  dip, as the cells' own values do. A start takes the state back from it, unless the lid has been
  opened since, so weak, empty and bad hold through a restart. Empty and bad are written only once
  a whole pulse has reset the relay, so a start that takes either back sends no pulse and goes back
  to sleep; before that the start resets the relay. The log keeps a record of 64 B an event, with
  its check, as the boot log keeps its starts, and gives the phone plain text, an event a line in
  `key=value`, read by any editor ([`FRAMES.md`](FRAMES.md#the-events-log)); its place is in
  [The flash](#the-flash). Starts and such events come a few times in the cells' life.

**The headroom,** at every pulse, whatever the cells' kind:

- **The headroom** is the voltage under the coil less the 2.1 V of empty: the same load each time,
  in a room, so it does not jump as a percentage would. It holds both the cells' voltage and their
  resistance, as under the coil they give their voltage at rest less the current through their
  resistance.
- **It is judged as a share of the headroom the cells had when put in:** fresh lithium cells, some
  3.6 V at rest, have far more of it than fresh NiMH cells, 1.2 V a cell (BK-3MCDE), so a share
  of their own serves every kind. Cells put in used have little of it at once: below *least
  headroom* they are weak whatever their share.
- **Alkaline cells slope all their life,** their resistance rising some six times (Energizer,
  Alkaline Handbook, 2018, fig. 10), so their headroom warns early. Lithium and NiMH cells stay
  nearly flat and fall at the end (L91GL0618, Discharge Profile; BK-3MCDE, Discharge); how long the
  fall lasts at the unit's draw, tens of µA, the sheets do not show, as their curves start at
  1 mA. With them the warning comes with the fall; how early is **open**.

**The values,** one table for every kind of cell, fixed in the firmware:

| value | what it does |
|---|---|
| *medium* | the share of the headroom the cells had when put in below which they are medium |
| *weak* | the share below which they are weak |
| *least headroom* | the headroom below which they are weak whatever their share: cells put in used |
| *most resistance* | the cells' resistance above which the start's test finds them bad |

- **The values are open,** read from the first units' dips.

## The processor's day

The processor sleeps in **System ON**, Zephyr's idle: the RAM kept, the clock running on GRTC and
the module's 32 kHz crystal ([`BM20E.md`](BM20E.md#the-sleep)).

- **Every 10 s** the clock wakes it for some milliseconds: it powers the sensor, reads it, compares
  the temperature with the program and the hysteresis, pulses the relay if the state must change,
  refreshes the watchdog and sleeps again. The processor runs at 128 MHz, 2.4 mA typical with no
  maximum given (Nordic's datasheet v1.0, 11.2.1.4), which the sums count. How long a reading takes
  is tried on a built unit.
- **The sensor's fault:** a reading that fails keeps the last temperature and shows `E1`; after
  three in a row, or with none since the start, the output is off until a reading comes, as common
  thermostats stop on a sensor's fault.
- **An open window:** where it is switched on, a fast fall of the temperature, such as 2 °C in a
  minute in a small room, stops the heating for a time, such as 20 minutes, or until the
  temperature rises again; the window shows in the bar. The fall, the time, and how well the sensor
  in its box feels the cold air are **open**.
- **The radio runs in the phone's window,** and on a network at its own wakes; then the processor
  goes back to sleep.
- **The watchdog,** WDT31, runs through the sleep in System ON, 32 s, refreshed at each wake; it
  stops in System OFF (8.29.2). It adds 2.1 µA to the sleep: 3.2 µA typical with it against 1.1 µA
  without, 32 KB of RAM kept in both (11.2.1.11, 11.2.1.1).
- **The module's 32 kHz crystal's accuracy** Fanstel does not give: what the clock gains or loses,
  and so its calibration, is **open** ([`BM20E.md`](BM20E.md#open)).
- **Nordic's errata** for the nRF54LM20A, and the revision the modules carry, are **to read**.
- **Asleep the rail draws some 16.6 µA at 25 °C,** the display 7 µA of it at most, the resistor at
  its switch's gate 2.2 µA, the processor 4.3 µA typical with no maximum given (11.2.1.1), its
  watchdog 2.1 µA and the front light's MOSFET 1 µA; what GRTC's toggling of VCOM adds is not
  given. With the readings, the phone, the relay, a whole rewrite of the display a minute and the
  front light, as assumed in [`calc/budget.py`](calc/budget.py), the cells give some 37 µA at 2.4 V
  and 42 µA at 2.1 V: some 325–370 mAh a year. On a Zigbee network, asking its parent every 7.5 s
  and awake an assumed 10 ms each time, receiving as Bluetooth does, 3.3 mA, as Nordic gives no
  figure for 802.15.4, some 44–50 µA: some 390–440 mAh a year. With a Bluetooth listener, an
  advertisement a minute, some 38–43 µA: some 335–380 mAh a year
  ([`calc/out/numbers.md`](calc/out/numbers.md)). Switching 200 times a day, beside a heater, adds
  some 5 µA: some 365–410 mAh a year, some 430–480 on a Zigbee network. The display's maxima are
  given at 25 °C alone and the processor's figures as typical alone; at 40 °C both are **open**.
- **A set of alkaline cells then lasts some 5.2 years, some 4.5 on a Zigbee network; a set of
  lithium cells some 13.3, some 11.3 on a Zigbee network,** where two years and three are asked
  ([`REQUIREMENTS.md`](REQUIREMENTS.md#the-power)). An alkaline cell is taken at 2000 mAh, what it
  gives down to 1.2 V at 10 mA, less the 3 % a year it loses by itself (Energizer E91, EBC-1102Q;
  Energizer's alkaline handbook, 2018); the unit ends lower, at 1.05 V a cell under the relay's
  load. A lithium cell is taken at 3400 mAh, where its voltage falls steeply, and it keeps some
  95 % over 20 years (Energizer L91, L91GL0618; Energizer's lithium handbook, form 12004-A); it
  holds some 1.7 V and then some 1.5 V, so the converter draws less from it than the sums' 2.4 V
  column says. These are the makers' typical figures at 21 °C, read off their curves; neither
  sheet gives a least capacity ([`calc/out/numbers.md`](calc/out/numbers.md)).

## The display

**A reflective memory LCD,** Kyocera TN0227ANVNANN-GN00: 2.27", 240 × 300 dots, black and
white, no light of its own ([`PARTS.md`](PARTS.md)). It **always shows:** each dot keeps its state
in the panel's own memory, and only the lines that change are written. It is read by daylight or a
room's light; in the dark, by the front light where it is fitted. It **lies wide,** 300 dots
across and 240 down, so that each of its 240 lines of 300 dots (TQ3C-8EAF0-E1YCA08-00, 7, 9-1)
is a row of the picture: a menu's row, changed, rewrites only its own lines.

- **Its lines,** all at 3.3 V: SCLK, SI and SCS, the SPI from the processor; RST, which turns the
  picture black while the memory is kept; VCOM, a square wave of 50 % with a period of 1 s, which
  the panel needs whether the picture changes or not (TQ3C-8EAF0-E1YCA08-00, 6-2, 8, 9-3). VCOM is
  low while RST is high.
- **At power-on** the panel's memory holds black and white at random (6-2): RST holds it black
  until the firmware has written the whole screen.
- **VCOM comes from GRTC,** the clock's counter, which runs while the processor sleeps: its channel
  CC[0] repeats by itself and toggles the pin through a GPIOTE task over DPPI, so that the
  processor is not woken for it ([`BM20E.md`](BM20E.md#the-port)); what it costs is not given.
- **It draws** at most 7.0 µA with a still picture and 57.5 µA rewritten whole every second, at
  25 °C (6-1); the sums take a whole rewrite a minute at most.
- **Its supply is switched** by a P-channel MOSFET, Hongjiacheng HL3401A, its gate on P0.05
  ([`PARTS.md`](PARTS.md)): off while the front is off and once the cells are spent, so that the
  panel draws nothing then. While the processor is held in reset, is being programmed or runs
  MCUboot, the pin floats, and 1.5 MΩ from the gate to 3.3 V hold the switch off: the gate leaks
  up to 100 nA (HL3401A Rev 2.0), 0.15 V across the resistor against the MOSFET's lowest
  threshold, 0.7 V; the pin's own leakage Nordic does not give, **open**. The pin holds the
  gate low against the resistor all the time the display is on, 2.2 µA from the rail
  ([the sums](calc/out/numbers.md)). It goes off as the
  panel's sheet wants (TQ3C-8EAF0-E1YCA08-00, 6-2):
  VCOM and the lines low, after 1 ms RST high, which turns the picture black, after 1 ms the
  supply off. The sheet then holds RST high until VDD is at ground; but VDD falls only with the
  panel's own draw, and a line held high would feed the panel through its input's protection, so
  RST goes low at once and no line stays high against the panel's dead supply. Whether the panel
  allows it is **open**, a question to Kyocera. Back on, RST holds the picture black until it is
  written whole, as at power-on, and VCOM starts 1 ms after RST falls (6-2, t2).
- **The front light, optional,** is a light guide laid over the panel with LEDs at its edge. The
  board keeps its places, not fitted: a connector of two pins for the light's two leads, JST SH,
  its resistance, a MOSFET on the low side driven by a timer's PWM, and the light sensor. Any such
  light serves, as every one found brings its LEDs out on two leads ([`PARTS.md`](PARTS.md)).
  While the radio sends, it is off. 100 kΩ from the MOSFET's gate to ground hold the light off
  while the pin floats, in a reset, in programming and in MCUboot; they draw 33 µA only
  while the light is on.
- **Its resistance** is made of resistors in parallel, to the value the light fitted wants.
- **How it lights,** set in the menu or from the phone ([The settings](#the-settings)):
  - **off:** never;
  - **at each press:** a press lights it at the brightness set;
  - **below the threshold:** a press lights it only when the light sensor finds the room darker
    than the threshold set. With *dynamic* on, the brightness follows the room's light: a little
    near the threshold, up to the brightness set in the dark.
  - **The brightness** is one number, 10 to 100 % in steps of 10 %, chosen with the arrows; the
    light stays on for the time set, 5 s as it comes.
- **Found by a pin:** P1.30 joins the connector's plus, behind the resistance ([The
  pins](#the-pins)). At each start the processor pulls it down through its own resistor for a moment
  and reads it: high, the resistance is fitted, and the front light's settings show in the menu;
  low, they stay hidden. The pin is then disconnected, its input off, and draws nothing.
- **Without the light sensor,** found at no address of the bus, the front light lights only off or
  at each press, at the brightness set; its resistance holds the current.
- **The sums take it fitted:** 20 mA at full duty, for 5 s twice a day, and the MOSFET's 1 µA all
  the time.
- **Open:** the light itself, measured on a piece, and its resistance, how the brightness rises
  from the threshold to the dark, and the MOSFET's leakage at 3.3 V (AOS AO3400A gives 1 µA at
  most at 30 V and 25 °C, 5 µA at 55 °C).

**The screen:** the date and the time on top; the room's temperature in large digits, a line, the
room's humidity; a line, and the bar of symbols at the foot.

| what it shows | how |
|---|---|
| the room's temperature | the large digits, all one size, with the degree sign, in °C or °F, rounded to the step set: 0.1, 0.25, 0.5 or 1 °C; a size smaller where it is wider, such as −10.25° |
| the room's humidity | below a line, a size smaller, in whole percent |
| the set temperature | in the room's place after a press of an arrow ([The buttons](#the-buttons)), with *set* in the bar |
| the date and the time | on top: the weekday and day.month. on the left; the time on the right, in 24 hours, or in 12 with AM or PM smaller |
| the sun, the moon, the snowflake or a holiday | in the bar: the sun while the sun's temperature holds, the moon while the moon's, the snowflake in its mode; in a holiday a suitcase and the day the program comes back, as `18.12.` |
| the heating or the cooling on | in the bar: a flame while the unit asks for heat, a snowflake while it asks for cold |
| an open window | in the bar: a window |
| the buttons locked | in the bar: a lock |
| the network | in the bar: the Zigbee sign, or the Bluetooth sign for a listener; Thread has no sign of its own yet ([`BM20E.md`](BM20E.md#open)) |
| the cells' state | in the bar: a cell, half for medium, empty for weak, crossed for empty, with an exclamation mark for bad ([The cells](#the-cells)) |
| the phone's window open | in the bar: the Bluetooth sign, blinking |
| an alarm on | in the bar: an alarm clock |
| the clock not set | in the bar: a clock |
| the output switched off by hand | `OFF` in the large digits; in the bar the snowflake where it still heats against frost, nothing else |
| a fault | `E` and a number: `E1` the sensor, whose last reading holds; after three failed in a row the output is off |

- **One main screen, kept simple:** no choice of layout, the set temperature shown only when it is
  wanted. The temperature's digits are 60 dots high, the humidity's 47, the date's letters
  DejaVu Sans Bold of 26 points, all fixed bitmaps. A test draws the longest values, such as
  −10.25°, 100 %, 12:59 PM and Wed 30.12., `OFF` and `E1`, with every sign of the bar, and checks
  that nothing touches or leaves the screen.
- **The blink,** switched on in the menu: once a minute the whole picture is inverted for half a
  second, so that a person at work sees from the corner of an eye that the unit lives, through the
  box's glass and in daylight. The second of its two whole rewrites is the minute's own: some
  1.4–1.6 µA more from the cells ([`calc/out/numbers.md`](calc/out/numbers.md)). Off as it comes.
- **The menu:** five rows at once, the chosen one inverted; a row that opens a further menu
  ends in `>`; the bottom line names what Esc does on its left and what OK does on its right, as the
  buttons lie. Without a press for 30 s the screen goes back to the main one, and a value being
  changed is not kept. An arrow held down repeats, faster after a while: after 0.5 s, 5 times a
  second, and 20 times a second after 2 s.
- **The week's screen:** on top the seven days, `1` to `7` from Monday, the day or the days chosen
  in a frame, and under each day the number of its program; below them, large, its digits 26 dots
  high, the program, the number of the change in it, its time and its sun or moon, as `P5-1 06:00`
  with the sun; at the bottom the day as 48 ticks across the display, 6 dots each, under the hours
  0, 6, 12, 18 and 24: a column from each half hour the sun holds, a dash from each the moon does,
  and a mark under the half hour of the change shown. OK goes to the next part and the arrows change
  it: the day, or the days 1–5, 6–7 or 1–7 together, as Salus's 091PRO groups them (its Quick Guide
  V02); the program of that day or of those days, P1 to P8; the change, 1 to 8; and in P5 to P8 the
  change's hour, its half hour and its sun or moon, or none, which leaves the change unused, shown
  as `--:--`; an unused change starts at 0:00. P1 to P4 are only shown. A change made in a program
  holds on every day that has that program. Esc keeps the week and P5 to P8, each program's changes
  put in time order, of two at one time the one with the higher number; Menu and the 30 s leave them
  unkept. With the clock by 12 hours the change's time carries AM or PM, as the clock's does, and
  the day's hours read 12, 6AM, 12PM, 6PM and 12. Z, with its own times and temperatures, shows a
  day as a list of its changes, a row each with its time and its temperature, as the menu's rows:
  the arrows scroll, OK goes to the next day, Esc back; it is only shown. An empty Z shows `Z
  empty`; T the same.
- **The main menu:** the mode (the program, the sun, the moon, the snowflake; no snowflake while it
  cools); the holiday (its days and its temperature, started there; none while it cools); the
  program (what runs, the week or Z, on Thread T; the week, edited; Z or T, shown); the temperatures
  (the sun's, the moon's, the snowflake's, the hysteresis, the sensor's offset); the clock (the
  time, the date, 12 or 24 hours, the time zone, summer time, DCF77 where it is found); the alarms
  (their days and times, the sound, the volume); the display (the temperature's step, °C or °F, the
  blink; the front light, where it is fitted); the open window; the function button, where it is
  found (off or on, its raise and its hours); the output and what it does when off; the network
  (none, Zigbee, Thread or Bluetooth, and joining); the information (the firmware, the cells' state
  and dips, the events); the factory reset. The password, the buttons' rights and their limits are
  set only from the phone ([the settings](#the-settings)).
- **The menus below the main one,** as the firmware builds them, a value on a row's right:

| menu | its rows |
|---|---|
| the holiday | one row: the days, 1 to 99, then the temperature, 5 to 30 °C by 0.5 °C, shown as `7 d 12.0°C`; while they are changed the title names the day the program comes back, as `to Fri 18.12.`; the last OK, *OK start*, starts the holiday; `no clock` while the clock is not set |
| the program | *Runs*: the week, or Z, on Thread T; *Week*, the week's screen; *Z*, on Thread *T*, its list |
| the temperatures | the sun, the moon and the snowflake by their symbols, by 0.5 °C; the hysteresis, ± by 0.1 °C; the sensor's offset, by 0.1 °C |
| the clock | the time and the date, by their fields; 24 or 12 hours; the zone, as UTC+1; summer time, off or auto; DCF77 where it is found |
| the alarms | *Alarm 1* and *Alarm 2*, each on or off, its days as `MTWTFSS` and its time; for both, the sound, 1 to 8, the volume, 1 to 4 or rising, the light while ringing and the snooze; a sound or a volume being chosen plays for 2 s |
| the display | the step, the units, the blink; where the front light is fitted, how it lights (off, at a press, in the dark), its brightness, *dynamic* and the threshold in lux with the light sensor, and how long it lights |
| the function button | *Button*, off or on; *Raise by*, 0.5 to 5 °C by 0.5 °C; *For*, 1 to 24 hours |
| the output | *Use*: heating, thermometer or cooling; *When off*: the snowflake or nothing |
| the network | none, Zigbee, Thread or Bluetooth; *Join*, which on Thread shows Matter's setup code, its QR code and its eleven digits, until the unit is joined |
| the information | the firmware's version; the cells: their state, their own values, their rest now, the headroom, the dips; the events, the newest first, the chosen one's date in the title |
| the factory reset | OK twice, the row asking *yes?* |

- **The words** on the screen are English, other languages **open**; the sun, the moon and the
  snowflake are their symbols in the menus too. The letters are DejaVu Sans
  ([`README.md`](README.md#acknowledgements)).

## The sensor

**Sensirion SHT45** gives the temperature and the humidity in one measurement: the temperature to
±0.1 °C typical and ±0.3 °C at most from −40 to 90 °C, the humidity to ±1.0 % RH typical (SHT4x
datasheet V7.3, tables 1 and 2, figure 13). It works from 1.08 V. One offset from the phone takes
away what is left. It is the kind with a membrane, SHT45-AD1F: a polyimide film of 40 µm over its
opening keeps dust and liquid out, for harsh conditions by IP68, and leaves the humidity's
response time as it is (6.1); the part stays 1.5 × 1.5 mm, 0.63 mm high (figure 16).

- **Powered from a pin only while it is read,** its I²C pull-ups on the same pin: it is up within
  1 ms and measures at medium repeatability within 4.5 ms, drawing at most 500 µA (tables 4, 5);
  some 0.2 µA on average ([`calc/out/numbers.md`](calc/out/numbers.md)). While it is off, SCL and
  SDA are held low (4.8).
- **The humidity** is shown below the temperature and reported to the phone and the network; it
  switches nothing.
- **Its place:** behind the box's vents, away from the wall and from the board's warm parts, with
  slots cut in the board around it; the unit itself draws too little to warm it. Its response, 2 s
  to 63 % on its own, depends on how it is fitted (table 2). A box closed tight lets the room's air
  reach it through an opening with a membrane, the sensor at the board's edge; how is settled when
  the board is drawn (**open**).

**TI OPT3001**, the light sensor, is fitted with the front light: it says whether the room is dark
enough to light it, and how bright. It shares the SHT45's pin, its I²C and its pull-ups, at 0x45
with its ADDR to its own supply (0x44, ADDR to ground, is the SHT45's) (SBOS681C, table 1).

- **Powered with the SHT45,** it starts shut down and draws at most 0.47 µA so, 2.5 µA converting
  in the dark at 3.6 V; 3.7 µA typical at full scale, with no maximum given (6.5). It works from
  1.6 V; its SDA, SCL and ADDR take up to 6 V whatever its supply, so the bus held low while the
  pin is off does no harm (6.1).
- **On a short press** the pin stays on: one reading takes 100 ms, at most 110 ms, and 3 ms more
  (6.5, note 5), then the light comes on or not; while it is on, the readings go on.
- **Open:** the threshold as it comes, the sensor's window in the box, and how much of the
  front light's own light reaches it.

**A DCF77 receiver,** optional, not fitted: a module bought with its ferrite antenna, for
77.5 kHz alone, on four pads soldered by hand: VCC, ground, T and PON. Any module with these four
leads serves.

- **Its supply** is the 3.3 V. PON, from P1.10, high holds it asleep and low wakes it; T, its pulses
  of the time, goes to P1.12, which wakes the processor by its level ([The pins](#the-pins)).
  Modules differ in T's polarity (Espruino, *DCF77*; a module's sheet on Parallax's forum);
  MAS6180B's own output is low while the carrier is whole and high during its drops, gives 5 µA and
  is pulled low asleep (MAS, DA6180B.003, pad notes 2 to 4).
- **Found by its pulses,** as T's level alone does not tell a module from none: at each start the
  processor wakes it for 3 minutes and reads T with no pull. Five seconds in a row, one level for
  0.1 or 0.2 s and the other for the rest of the second, find it, and the short level is taken as
  the drop. A find is kept in the flash with the settings ([The flash](#the-flash)), through a
  change of cells and a factory reset; a module that hears no signal in those minutes is not found
  until the next start. The 3 minutes at 85 µA cost about 4 µAh a start.
- **What it draws:** sellers give 1.1–3.3 V and 85 µA at most, with no maker's sheet and no figure
  asleep. MAS6180B, one such receiver, draws 31–68–85 µA at 3.6 V and 0.1 µA at most asleep, and
  starts within 1.3–3.5 s when woken by its power-down input (MAS, DA6180B.003, electrical
  characteristics). Received once a day for two to five minutes at 85 µA it adds 0.12–0.3 µA.
- **Switched on in the menu,** where it is found; the time it gives counts as confirmed.
- **When it listens:** at 3:00 of the unit's time each day; with the clock lost, at the start and
  each hour after. It sleeps again as soon as two minutes in a row agree, the clock set as the
  next minute begins, or after 5 minutes. Each minute's code carries the time of the minute that
  follows, with CET or CEST, the weekday and three parities; a minute with a parity wrong, a field
  out of its range or a weekday not the date's is dropped, and a leap second's minute of 60 marks
  is not used (PTB, *DCF77 time code*; D. Mills, *Time and Standard Frequency Station DCF77*).
- **JLCPCB has no such module,** nor a ferrite antenna; MAS6180C is listed as a chip alone:
  the module is soldered by hand.
- **Open:** the module, its pitch and its antenna's place in the box; the display's and the
  converter's noise at 77.5 kHz, tried on the first unit. A hall of steel takes no signal.

**The alarm's piezo,** a passive piezo transducer sealed to IP67, Same Sky CPT-1495CI-300
([`PARTS.md`](PARTS.md)), lies between the outputs of a bridge of its own, a second DRV8210 as the
relay's, fed from 3.3 V. The bridge's inputs are P1.06 and P1.27, PWM22's channels 0 and 1, the
second the first turned over ([The pins](#the-pins)): one high and the other low, the bridge drives
the piezo one way or the other, never coasting or braking while it rings (TI SLVSFY8B, table 8-3).
The PWM drives it both ways at 4.25 kHz, its own, or at a tone below it, by itself, 6.6 V from peak
to peak; the processor sets the tones of a sound.

- **Four volumes by the duty, and a fifth rising:** the tone's strength follows sin(π × duty):
  50 % full, 20 % some −4.6 dB, 10 % some −10 dB, 5 % some −16 dB. What the ear hears is tried on
  the first unit. The bridge's dead time, 500 ns typical alone (7.5), takes little of the shortest
  pulse, 11.8 µs at 5 %. Rising starts at 1 and goes up a step each 20 s, full within a minute.
- **Eight sounds,** fixed in the firmware: four short beeps and a pause; two tones in turn without
  a pause; fast short beeps; three beeps rising; a trill of two near tones; beeps coming faster;
  a double beep; a tone gliding up and down. The top tone is the piezo's own, 4.25 kHz; the others
  lie below it, 3.4 to 4.1 kHz, on the slope of its response, so they sound weaker: some 91 dB at
  its peak near 4.2 kHz, some 72 dB at 3 kHz (Same Sky CPT-1495CI-300 rev 1.03, the frequency
  response). One sound and one volume serve both alarms.
- **The front light rings too,** where it is fitted and the cells are not weak: as set, blinking
  by itself 0.5 s lit and 0.5 s dark, lit, or dark, at 10 %, some 2 mA of the most it may take.
  While a sound being chosen plays, the light gives 10 % at most, so the piezo never draws with
  the light at its full ([The supply](#the-supply)).
- **The bridge, not the pins, drives it:** the pins give the bridge's inputs 50 µA at most each at
  3.3 V (SLVSFY8B 7.5), against the 4 mA Nordic gives a pin of P1 at high drive (Nordic's datasheet
  v1.0, 11.7.1); the bridge gives the piezo's edges, up to 1.76 A (7.3). With both inputs low,
  between the beeps and at rest, it coasts and sleeps by itself within 0.9–2.6 ms, at most 55 nA
  (VM 5 V, 27 °C); it wakes within 100 µs, a little of each beep's start (7.5). It is the relay's
  type, so the board carries no new one.
- **What it draws:** at rest the bridge asleep alone; ringing, the piezo at most 12 mA at 10 V from
  peak to peak, less at 6.6 V (Same Sky CPT-1495CI-300 rev 1.03), and the bridge at most 3.6 mA
  (7.5): an alarm rung a minute a day at full volume costs some 17.5 µA from the cells by these
  maxima ([`calc/out/numbers.md`](calc/out/numbers.md#switched-on-in-the-menu)). Its sound at
  6.6 V is **to read**. A piezo is a capacitor, and each edge of 6.6 V charges its 20 nF at once. A
  resistor in series holds the edge: 470 Ω to 14 mA, at the cost of 3 % of the voltage at 4 250 Hz
  ([`PARTS.md`](PARTS.md)); with the piezo at its most, 26 nF, it takes some 5 mW of the 62.5 mW it
  is rated for.

## The relay

- **A bistable relay with one coil:** a pulse one way sets it, a pulse the other way resets it;
  between pulses it draws nothing and keeps its state.
- **A test pulse each day:** when the relay has not switched for 24 hours, the processor sends one
  pulse the way it already stands, and again every 24 hours while nothing switches. It moves
  nothing, holds the relay where the firmware has it, and shows the cells' dip under the coil's
  load ([The cells](#the-cells)). The six pulses a day of the sums cover it
  ([`calc/out/numbers.md`](calc/out/numbers.md)). Whether it is heard is **open**, tried on the
  first unit. TE's sheet says nothing of a pulse the way the relay already stands (PE bistable, Rev.
  0717): **open**, a question to TE.
- **The bridge drives the coil both ways** and returns the coil's energy to the cells through its
  own diodes when it stops, so no suppressor is needed. The bridge sleeps by itself when both its
  inputs are low.
- **At the cells' end** the coil still gets some 2.0 V against the 1.65 V that sets it, a margin of
  some 20 %; at +40 °C the copper's resistance, and with it the set voltage, rise by some 7 %, and
  the margin falls to some 14 % ([`calc/out/numbers.md`](calc/out/numbers.md)). TE gives the coil's
  figures at +23 °C and the relay for −40 to 85 °C (Rev. 0717, pp. 1 and 2). At −20 °C the coil
  draws some 120 mA at its rated voltage.
- **With fresh cells** the bridge is switched by the timer at tens of kHz, so that the coil's
  average stays at its rated 2.2 V (a duty of some 64 % at 3.6 V); the coil's inductance smooths
  the current. One input stays high through the pulse and the other is switched, so that the bridge
  drives and brakes in turn, the current running on through its two low sides between (SLVSFY8B,
  table 8-3). The share that drives is 2.2 V over what the cells give the coil through the bridge's
  1.05 Ω, worked out again from each sample of the cells under the load: some 77 % at 3.0 V, all of
  it from some 2.3 V down. A pulse at the full voltage is not for this coil: TE lets a reset have
  120 % of the rated voltage at most, 2.64 V, given at −40 °C, and speaks of shorter pulses at a
  higher voltage only on demand (Rev. 0717, p. 1). With a USB cable in, the reading ends at 4.5 V
  of the line ([`BM20E.md`](BM20E.md#the-port)), so from USB's most, 5.5 V, the coil gets 8 % over
  its rated voltage at most.

## The buttons

Five buttons in a cross, and a sixth beside it if fitted:

|  | up |  |
|---|---|---|
| **Esc** | **Menu** | **OK** |
|  | down |  |

- **Menu,** larger than the rest and marked with the on/off sign, is always fitted; the four around
  it are fitted together or not at all; the function button is optional.
- **Each means the same in every menu:** up and down move through the rows or change a value; OK, on
  the right, opens a row, starts changing a value, keeps it and moves on to its next field (the
  hours, then the minutes); Esc, on the left, goes back one step without keeping; Menu goes back to
  the main screen without keeping.
- **Outside the menu** a first press of up or down shows the set temperature in the room's place;
  the next ones change it by 0.5 °C, from 5 to 30 °C, until the program next changes between the sun
  and the moon, and in a holiday until it ends, where the buttons' rights allow it; 5 s after the
  last press the room's shows again, as it does after the function button's raise.
- **Every press** lights the front light, where fitted, as it is set ([The display](#the-display)).

| the Menu button | what happens |
|---|---|
| a short press | the menu, where the buttons are free |
| a hold of 5–10 s, then let go | the phone's window opens for 2 minutes; the Bluetooth sign shows at 5 s |
| a hold of more than 10 s | **the output off:** `OFF` shows at 10 s; it stays off until it is cancelled from the phone ([`FRAMES.md`](FRAMES.md#the-items), command 3) or by another hold of 10 s; neither the program nor a restart cancels it, a factory reset does; against frost it still heats below the snowflake's temperature, as *When off* is set ([The settings](#the-settings)) |

**As it comes they may do everything, so a unit at home is set at its own buttons; only the phone or
the gateway locks, limits or unlocks them:**

| setting | what the buttons may do |
|---|---|
| free, as it comes | everything in the menu, the week's program too |
| within limits | up and down change the set temperature between the lowest and the highest set beforehand |
| locked | nothing; Menu keeps its two holds and the function button its raise |

Every change of the buttons' rights is kept in the events.

**The function button**, if fitted and switched on, raises the set temperature for some hours, as
the party mode of common thermostats does: let go after a hold of 2 to 5 s it raises it by the
amount set, 0.5 to 5 °C, for the hours set, 1 to 24, **2 °C for 2 hours** as it comes. Through those
hours the set temperature stays as raised, whatever the program changes; at their end it is again
what it was before, or the program's, where the program changed meanwhile. So Salus's 091PRO
overrides its program for a number of hours (its Quick Guide V02, Party Mode), Computherm's Q7 for 1
to 99 hours (its manual, 5.2) and Watts 760 for 1 to 24 hours (its guide N304/R04, the TIMER mode);
they enter the temperature itself, and the raise by an amount is the unit's own. Its safeguards:

- found by its first press, as a button not pressed reads like none; the find kept in the flash with
  the settings, and its row in the menu shown from then on;
- off as it comes, switched on in the menu or from the phone;
- a hold of 5 s raises nothing and opens its menu, where the buttons are free; where they are locked
  or within limits it only raises, by the values set beforehand;
- a press during a raise adds nothing and lengthens nothing, nor does a clock set back;
- no higher than the highest limit, where the buttons are locked or within limits, and 30 °C at
  most;
- a new mode, a new program or a new temperature in the settings ends the raise;
- every press kept in the events with its time.

Every button's pin and the lid switch's wake the processor by sensing their level, on P0, P1 and
P3, as P2 cannot wake it ([The pins](#the-pins)).

## The settings

Each is one byte ([`FRAMES.md`](FRAMES.md#the-settings)), set from the phone and, where the column
says so, from the gateway; at the unit, where the buttons are free, from the menu.

| setting | values | as it comes | at the unit | from the gateway |
|---|---|---|---|---|
| the clock | the date and the time, kept through a quick change of cells ([The supply](#the-supply)) | not set, the clock sign shows | yes | yes |
| the mode | the program; the sun all the time; the moon all the time; the snowflake, against frost, all the time; a holiday, to its end | the program | yes | no |
| the sun | a temperature, 5 to 30 °C, by 0.5 °C | 21 °C | yes | no |
| the moon | a temperature, 5 to 30 °C, by 0.5 °C | 17 °C | yes | no |
| the snowflake | a temperature against frost, 5 to 17 °C, by 0.5 °C | 7 °C | yes | yes |
| what runs in the program's mode | the week; Z, from the Zigbee gateway; on Thread T in Z's place, Matter's ([`BM20E.md`](BM20E.md#the-radio)) | the week | yes | yes |
| the week | each day's program, P1 to P8 | P5 every day | yes | no |
| P5 to P8 | each a day of up to 8 changes, each on a half hour, to the sun or to the moon | each the sun from 6:00, the moon from 22:00 | yes | no |
| the holiday | its days, 1 to 99; its temperature, 5 to 30 °C, by 0.5 °C; the day it ends, kept when it starts | 7 days, 12 °C | yes | no |
| Z | the Zigbee gateway's weekly schedule, as it sends it: up to 48 changes a day, each a time to the minute and a temperature | empty | no | yes |
| the set temperature | the sun's or the moon's, or Z's own; the arrows change it until the program next changes, and in Z the gateway too; in the sun's, the moon's or the snowflake's mode, which no program changes, until the mode is changed; in a holiday the holiday's, the arrows changing it until its end | from the program | yes; within limits too | in Z |
| the hysteresis | ± about the set temperature, ±0.1 to ±5 °C by 0.1 °C, as the heating wants | ±0.2 °C | yes | no |
| the sensor's offset | ±3 °C, by 0.1 °C | 0 | yes | no |
| the lowest and the highest temperature | the range of *within limits*, by 0.5 °C | the whole range, 5 to 30 °C | no | yes |
| the buttons' rights | free, within limits, locked | free | no | yes |
| the temperature shown | by 0.1, 0.25, 0.5 or 1 °C | 0.1 °C | yes | no |
| the units | °C, °F | °C | yes | yes |
| the clock's hours | 24, or 12 with AM or PM | 24 | yes | no |
| the time zone | by whole hours from UTC, −12 to +14, shown as `UTC+1` | +1 | yes | yes |
| summer time | auto, by the EU's rule; off, winter time all year | auto | yes | no |
| the alarms | two, each on or off, with its days of the week and its time to the minute | off; the first Monday to Friday at 6:00, the second Saturday and Sunday at 8:00 | yes | no |
| the alarms' sound | one of eight, for both | the first | yes | no |
| its volume | 1 to 4, or rising from 1 to 4 within a minute | 4 | yes | no |
| the light while an alarm rings | blinking, lit or dark, at 10 %; where the light is fitted | blinking | yes | no |
| the snooze | off, 5, 10 or 15 minutes | 10 minutes | yes | no |
| the front light | off, at each press, below the threshold; where it is fitted | below the threshold | yes | no |
| its brightness | 10 to 100 %, by 10 % | **open** | yes | no |
| *dynamic* | on, off: below the threshold the brightness follows the room's light | off | yes | no |
| its threshold | lux, for the light sensor | **open** | yes | no |
| how long it lights | seconds | 5 s | yes | no |
| the blink | off, once a minute | off | yes | no |
| the open window | off, on | off | yes | no |
| the function button | off, on; its raise, 0.5 to 5 °C, by 0.5 °C; its hours, 1 to 24; where it is found | off; 2 °C for 2 hours | yes | the hours |
| the output | heating, cooling, or locked as a thermometer; cooling chosen in the snowflake's mode puts the moon in its place | heating | yes | yes |
| when off | the output switched off by hand: the snowflake, heating below its temperature against frost; or nothing, all off; heating only | the snowflake | yes | no |
| the network | none, Zigbee 3.0, Thread with Matter, a Bluetooth listener; one at a time; a change leaves the network the unit was on | none | yes; joining is started only at the unit | no |
| DCF77 | off, on; where it is found | off | yes | no |
| the password | at least 8 characters | none | no | no |

Fixed in the firmware: a reading every 10 s, the phone's window of 2 minutes, the holds of 5 and
10 s; the cells empty at 2.1 V under the coil's load, a pulse cut at 1.8 V, the cells' values and
the 32 dips kept ([The cells](#the-cells)); the open window's fall and time; the wake to the parent
on Zigbee, every 7.5 s.

- **Eight programs of a day, fixed and one's own, and a week that names one of them for each day,**
  as Salus's 091PRO has its nine (its Quick Guide V02: a program for each day, six preset and three
  one's own, the days set one by one or as 1–5, 6–7 and 1–7). In the week's place can run Z, the
  gateway's week, and on Thread T. What runs gives the temperature, and the heating follows it with
  the hysteresis ([The display](#the-display) shows a day).
  - **Whatever runs is a week of changes, kept in one record:** a change is its minute of the day
    and what it sets, 4 B, up to 48 a day from Monday. What it sets is a temperature by 0.01 °C, or
    the sun or the moon, which stand for the two set temperatures. A change holds until the next
    one, through midnight and through the days that have none. The unit's own week is put into that
    record from the seven days' programs.
  - **P1 to P4, fixed,** the four days of Watts 760's first programs (its guide N304/R04, page 4),
    the sun in the hours given and the moon in the rest: P1 7–9 and 18–23; P2 7–9, 12–14 and 18–23;
    P3 8–23; P4 7–19.
  - **P5 to P8, one's own,** each up to 8 changes, each on a half hour, to the sun or to the moon;
    as they come, the sun from 6:00 and the moon from 22:00. A day whose program has no change keeps
    what the day before left, and a week with none at all holds the moon. The thermostats read allow
    2 to 12 changes a day: Danfoss's TP5000 Si 2, 4 or 6 (its guide, option 40), Salus's RT510 six
    (its manual, the programmes), Computherm's Q7 one fixed and six free (its manual, 1), Watts 760
    up to 12 (its guide N304/R04, page 1). The half hour as the step and the day drawn as a bar are
    the unit's own: no thermostat read has them.
  - **The week,** each day's program, P5 every day as it comes. It and P5 to P8 are set at the unit
    and from the phone, as the sun's and the moon's temperatures are, and by no gateway. A program
    changed is changed on every day that has it.
  - **Z from the Zigbee gateway,** a week of its own times and temperatures, kept as it comes and
    run by the unit while the gateway is away: up to 48 changes a day, each a time to the minute
    and a temperature by 0.01 °C, a day's changes in time order, the temperatures within 5 to
    30 °C. So Danfoss's Ally keeps a gateway's schedule without changing it, in RAM (its Zigbee
    Cluster Specification, Ally 1.12, 09-04-2021); Z lives in RAM too, with a copy of the day in
    the flash ([The flash](#the-flash)).
  - **Over Zigbee** ([The network](#the-network)) the gateway's weekly schedule (Set Weekly
    Schedule) becomes Z, read back by Get Weekly Schedule and emptied by Clear Weekly Schedule; a
    schedule received is only stored, and changes no program. In Z the gateway's occupied setpoint
    (0x0012) changes the set temperature until Z next changes, held in RAM.
  - **The gateway chooses Z** by bit 0 of the programming operation mode (0x0025), as the Ally has
    it, 0 a set temperature and 1 the schedule: 1 runs Z with its schedule; 0 keeps Z with its
    schedule stopped, the set temperature held and changed only by the arrows and the gateway. The
    unit reports 1 only while Z runs with its schedule, 0 under any other program or mode; bits 1
    and 2 are not used and read 0.
  - **An empty Z** does as Z stopped: it holds the set temperature, and where it has none since a
    start, the moon, as when Z's copy is broken ([The flash](#the-flash)).
  - **The counts:** 48 changes a day (Number of Daily Transitions, 0x0022) and 254 a week (Number of
    Weekly Transitions, 0x0021), the most a byte holds, as 0xff is an unsigned byte's invalid
    number (ZCL 075123r02ZB, table 2.15). The Ally reports a day's count times seven, 6 and 42;
    48 times seven, 336, does not fit a byte. A gateway that keeps to the count sends 254 changes
    at most, and the unit takes all 336.
- **The snowflake is a mode,** not a program: it holds its temperature all day, every day,
  until the mode changes, as a building lowered to frost for a night must be heated through again.
- **Summer time, auto,** runs from 01:00 UTC on the last Sunday of March to 01:00 UTC on the last
  Sunday of October (Directive 2000/84/EC, articles 2 and 3); off holds winter time, should summer
  time be dropped.
- **The hysteresis is even about the set temperature,** as Computherm's Q7 has it (its manual,
  1 and 3.4: ±0.1, ±0.2 as it comes, or ±0.3 °C) and Salus's RT510 (its installation manual, the
  DIP switches: ±0.5 or ±0.25 °C): the heating starts at the set temperature less the hysteresis
  or below and stops at the set temperature plus it or above, and between them stays as it is. At
  21 °C and ±0.2 °C it starts at 20.8 °C and stops at 21.2 °C. It is set by 0.1 °C and no finer:
  the sensor's readings at medium repeatability scatter by 0.07 °C (SHT4x datasheet V7.3,
  table 2).
- **Cooling is the heating turned over,** as Computherm's Q7 has both on the same contact (its
  manual, 3.3): the unit turns the room's and the set temperature over and regulates as it heats,
  so the contact closes at the set temperature plus the hysteresis or above and opens at the set
  temperature less it or below, and an open window is found by a fast rise. Every off stays off,
  the relay reset: the lid, spent cells, the open window, the output off by hand, a start. The
  wiring stays on the contact that closes; the snowflake's mode is not offered while cooling.
- **No control by PID in the unit:** a boiler that modulates knows its power and its water and
  controls itself; the unit gives it the room's temperature as often as the gateway asks, such as
  once a minute.
- **The clock at a start,** three cases:
  - **a new unit:** the moon, as a mode, and the clock's sign; a factory reset keeps the clock,
    as it clears what was set and not what the unit knows;
  - **the clock kept through a change of cells:** the program runs on; the processor knows it by a
    mark in a register that only a power-on clears and a whole record of the clock in the RRAM,
    found at the start ([`BM20E.md`](BM20E.md#the-port));
  - **the clock lost, the program kept in the flash:** the moon until the time is set and
    confirmed, or comes from the phone, the gateway or DCF77; in the menu the time set leads
    straight on to the date, and OK at the date's end confirms both; the program may be changed
    meanwhile, and runs once the time is confirmed. A mode that needs no
    clock, the sun, the moon or the snowflake, holds on.
- **Two alarms,** as on a phone but two: each rings on its days at its local time until a button is
  pressed, at most 10 minutes; one for the working week and one for the weekend, say. More would
  come with the firmware. With the snooze set, a short press of any button silences the ring, and it
  rings again so many minutes on; any button held 2 s stops it, the snooze too. With the snooze off,
  a press stops it. The press does nothing else; a ring unanswered stops after 10 minutes, with no
  snooze. None rings while the clock is lost, nor once the cells are empty. A kernel timer, at most
  an hour ahead, holds the nearer of the alarms and the snooze, so the processor wakes at that
  minute ([`BM20E.md`](BM20E.md#the-port)); it is planned again at every reading, so a change of the
  alarms, the clock, the zone or summer time holds within 10 s.
- **A factory reset** clears the program, the settings and the password, and takes the unit off
  its network, whose keys it erases; the clock, the events' log and what the unit found fitted
  stay, and the log keeps the reset. It is made from the menu, where the buttons are free; from
  the phone, with the password; or by the reset button behind the cells' cover, held for 5 s
  with the cells in, which also saves a unit whose password is forgotten: the front is off then,
  the unit asleep, and that button alone still works. Whoever opens the box can so unlock it; the
  lid switch keeps the opening in the events.
- **What runs for a time runs by the unit's own count of seconds,** not by the clock: the phone's
  window and its lock, the function button's hours, the open window's pause, the day between
  two test pulses. Setting the clock, by hand, from the phone, the gateway or DCF77, ends none of
  them early and stretches none.
- **The ranges, as common thermostats have them:** the set temperature 5 to 30 °C, as Danfoss's
  TP5000 Si (its guide) and Siemens's RDH100 (A6V10954413, 2018-11-20), which narrow it by an upper
  and a lower limit as *within limits* does; the snowflake 5 to 17 °C, as the frost temperature of
  Salus's RT510 (its manual, parameter d03); the sensor's offset ±3 °C, as the RT510 and
  Computherm's Q7 (its manual, technical data).
- **Kept always, in the processor's own RRAM** ([The flash](#the-flash)): the table is 182 B, P5 to
  P8 128 B of it, the password's key and its salt 48 B more; Z, 1344 B, lives in RAM with its copy
  of the day ([The flash](#the-flash)). A unit on Zigbee then has its programs at once after a
  change of cells, Z as of its last copy, and keeps them while its gateway is away.
- **A holiday, as common thermostats have it:** a number of days, 1 to 99, and a temperature of its
  own, 5 to 30 °C, 12 °C as it comes, both kept for the next time. So Computherm's Q7 holds a
  temperature for 1 to 99 days (its manual, 5.3), Salus's 091PRO for a number of days (its Quick
  Guide V02, Holiday Mode) and Watts 760 for 1 to 44 days (its guide N304/R04, the TIMER mode). The
  unit keeps the day the holiday ends, today and the days counted on, shows it beside the holiday's
  sign, and from the start of that day runs the program again; a change of cells ends no holiday,
  and a clock lost ends none until it is set. Another mode chosen in the menu ends it sooner, as
  Fenix's TFT ends its own by a change of mode (its guide n735, 4.6). It is started with the clock
  set, and not while the unit cools.
- **The unit keeps a week and one holiday:** a calendar of months is the gateway's, which changes
  what runs or the set temperature at any time.

## The flash

The module's memory is RRAM, 2036 KB, which the firmware calls the flash; MCUboot and both programs
lay it out the same ([`BM20E.md`](BM20E.md#the-radio)).

| from | size | what |
|---|---|---|
| 0x000000 | 96 kB | MCUboot, the loader, with its serial recovery over USB |
| 0x018000 | 896 kB | the first slot: the program running, Zigbee's or Thread's with Matter |
| 0x0F8000 | 896 kB | the second slot: the other program |
| 0x1D8000 | 4 kB | not used |
| 0x1D9000 | 4 kB | Matter's factory data |
| 0x1DA000 | 48 kB | Matter's settings |
| 0x1E6000 | 4 kB | the unit's: Z's copy of the day |
| 0x1E7000 | 8 kB | the settings |
| 0x1E9000 | 16 kB | the events' log |
| 0x1ED000 | 16 kB | the boot log |
| 0x1F1000 | 4 kB | the clock's ring |
| 0x1F2000 | 44 kB | the Zigbee add-on's storage, ZBOSS's data and its product configuration, to the end |

- **The RRAM is written by words of 128 bits** and needs no erase; the core's erase of a page of
  4 kB writes 0xFF over each word not already so. A word takes at least 10 000 writes (Nordic's
  datasheet v1.0, 11.17.1), and each round of a page costs its words two, the write and its
  erase: 5 000 rounds. Zephyr's driver commits the RRAM's write-buffer at the end of each write,
  before the processor can sleep ([`BM20E.md`](BM20E.md#the-port)).
- **The settings:** each change writes a whole new copy of 240 B, with the password's key and
  salt, what the unit found (the function button, DCF77 and its polarity), its number and a
  check, and the newest whole copy counts; when a page is full, the other is erased and takes the
  next copy, the newest staying in the full page until then. A page holds 17 copies, so the
  settings take some 150 000 changes, 20 years at 20 a day.
- **The network's data** are the stacks' own: ZBOSS keeps its keys and its data in its part of
  the RRAM and Matter its settings in theirs, so that the unit rejoins after a change of cells
  without pairing ([`BM20E.md`](BM20E.md#the-radio)).
- **Z's copy of the day:** Z lives in RAM, as on Danfoss's Ally; where Z changed, it is written when
  the day closes (below), when the cells' cover comes off and when the cells turn weak, while they
  still erase a page safely, with its check and the gateway's choice whether it runs to its own
  page, some 13 years even if Z changes every day ([`BM20E.md`](BM20E.md#the-port)). T, on Thread,
  is kept the same way; over Matter it is not filled yet
  ([`BM20E.md`](BM20E.md#open)). After a change of cells or an update Z is read back; where its
  copy is broken, the moon holds until the gateway sends Z again.
- **The logs are rings:** lines and records are only added, and a full ring erases its oldest page.
  The day closes at midnight of the unit's time, fixed in the firmware. The events' log takes a
  record of 64 B at each event, 256 in its 16 kB, read from the phone at any time. The boot log
  keeps its 64 records of 64 B
  ([`BOOTLOG.md`](https://github.com/Project-NIC/NIC-SDK/blob/main/BOOTLOG.md)); a record written
  again as the start goes takes a new place, the newest copy counting, so 16 kB hold the last 64
  starts written up to three times each.
- **A write cut by a power loss** fails its check and is passed over. No write runs during a coil
  pulse.
- **A new firmware comes by the USB cable,** on the USB-C behind the cells' cover: the page asks the
  unit over the cable to restart into MCUboot, which waits 3 s for one at a start only with the
  cable in, as NIC-SDK's VBUS gate has it, and writes both programs, one into each slot, in either
  order; the unit then runs the one its network wants ([`BM20E.md`](BM20E.md#the-port)). Once a
  program begins to come MCUboot stays in its recovery until the page restarts it; built, not tried
  on a unit. The first one comes by a programmer on Tag-Connect's pads ([The pins](#the-pins)). A
  program comes over the cable alone, never over Bluetooth: both slots hold one, so a new one would
  have no room of its own ([`WHY.md`](WHY.md#the-link-to-the-phone)). The unit is set over Zigbee,
  Thread, Bluetooth and the cable alike. Neither Zigbee's nor Matter's own updates over the air are
  used: each would write its image into the second slot, over the other program.
- **No memory outside the processor:** the data are some tens of kB.

## The board

- **One board carries everything,** the cells' contacts soldered to it and the box's bay put over
  them, no holder. It hangs on the boiler's wires, and the whole insert comes out of the
  box on them; for a single unit one board costs least.
- **One lid switch watches the front.** The cells cannot be reached without taking the front off,
  so no switch under each cell is needed. The switch is a changeover: its common goes through
  330 Ω to a pin held by 10 nF to ground, its contacts to 3.3 V while the front is on and to ground
  as it comes off. It draws nothing in either position; each switching moves the capacitor's
  charge, some 10 mA for a few microseconds, which wets the gold contacts, whose least load is
  given as 1 mA at 5 VDC, a steady one (Omron D2F); whether a pulse serves as well is not given.
  With the front off the unit resets the relay, switches the display off and sleeps, woken by the
  switch or the USB cable alone, so that the rail's capacitors carry it through the change
  ([The supply](#the-supply)); with the cable in it stays awake.
- **The 230 V side is cut off by a slot of 2 mm** milled through the board: the relay's contact
  pins, the terminals and their tracks on one side, everything else on the other. The slot runs
  under the relay too, between its coil's pins and its contact's, and on past the copper, so that
  no path along the surface round its ends is shorter than 4 mm
  ([`REQUIREMENTS.md`](REQUIREMENTS.md#the-insulation)).
- **Copper stays 1 mm at least from the slot's edges,** so that 4 mm of air at least lie between
  the two sides: no less than the relay keeps itself, 3.2 mm in air and 4 mm along a surface,
  tried by TE at 4000 Vrms between its coil and its contact (TE PE bistable, Rev. 0717). The slot
  of 2 mm alone would be less than the relay needs for the same trial.
- **Solder mask on both sides, and the board coated** on both sides after assembly, the slot's
  edges too: a margin against damp and dust, not counted in the insulation.
- **Screw terminals,** two poles at 5 mm ([`PARTS.md`](PARTS.md)), covered, and the boiler's wires
  relieved of strain, as the board hangs on them while the cells are changed.
- **The board stands on the front's plastic posts,** its screw holes on the low-voltage side alone,
  4 mm at least from the 230 V copper. With the box closed, 2–3 mm of air at least lie between the
  back cover and the ends of the pins on the board's back, not the board itself. The box is of
  ABS, its wall 1 mm at least; ABS holds some 20 kV/mm (Röchling, SustaABS grey, IEC 60243), so
  the wall alone holds some 20 kV.
- **The first unit is tried at 4 kV AC,** 50 Hz, for a minute, without a breakdown: between the
  230 V terminals joined and the low-voltage side joined, both poles of the cells; and between the
  terminals and a metal foil round the closed box.
- **A label in the cells' bay:** only AA cells of 1.5 V, or NiMH. Two lithium-ion 14500 cells fit
  the same contacts and give 8.4 V when full, over the converter's 5.9 V at most (SLVSET3D 6.1); the
  unit has no guard against them ([`WHY.md`](WHY.md#the-supply)).

## The pins

The module's pads, the processor's pins and their functions, and the pads left free, are in
[`BM20E.md`](BM20E.md#the-pins).

- **The programmer's pads:** Tag-Connect's TC2030-NL footprint for its TC2030-CTX-NL cable, no
  part: 1 3.3 V, 2 SWDIO (J3), 3 the reset (G2), 4 SWDCLK (K3), 5 ground, 6 not connected
  (Tag-Connect's TC2030-CTX sheet); no paste on its pads, no track or via in its keep-out.
- **No VBAT:** the module has none; the clock is kept through a change of cells by the rail's
  capacitors alone ([The supply](#the-supply)).
- **After a reset,** until the firmware sets the pins, the bridge's inputs are held low by their
  own pull-downs of 100 kΩ (SLVSFY8B, 7.5), so the bridge sleeps.

## Against the tricks

- **Without power the output is off.** The relay keeps its state, so the unit switches it off
  itself before power is lost:
  - **the lid switch:** the cells' cover holds it on 3.3 V; as the cover moves, the relay is reset
    while the cells are still in, and where that pulse is cut, again every 10 s until one is whole;
  - **empty or bad cells:** the relay is reset before the unit sleeps ([The cells](#the-cells)).
- **USB alone cannot do that:** with the cells out or dead and the front on over the cable, nothing
  is left for a pulse once the cable is pulled. A relay that is set then stays set until the unit
  has power again, and its start resets it.
- **Every start resets the relay first,** except one that finds the cells written empty or bad, as
  the relay was reset before that was written ([The cells](#the-cells)).
- **The clock runs through a quick change of cells** on the rail's capacitors
  ([The supply](#the-supply)).
  A unit whose clock is lost holds the moon until the clock is set again
  ([The settings](#the-settings)), so taking the cells out gives nobody more warmth.
- **The events** are kept with their time: the lid opened, the output off by hand, the function
  button, the buttons' rights changed, the network joined or left, the cells weak or empty, a
  pulse cut, the clock lost, a factory reset. The network joined is written when the unit comes
  onto one after being off any, not at each start; left, when the unit leaves or the gateway
  removes it.

The last resort, if the unit itself fails, is the boiler's own: a jumper on its thermostat input.

## The phone

- **A web page using Web Bluetooth,** in Chrome or Edge, installed as an app: after it is installed
  once, it works without the internet; only the data go over the air. A QR code on the box leads to
  the page. The page is in [`page/`](page/README.md); where it is served from is **open**.
- **The USB cable serves as Bluetooth does,** by Web Serial in Chrome or Edge on a computer, and
  over WebUSB in Chrome on an Android phone, as its Web Serial reaches USB only from Chrome 148
  ([`WHY.md`](WHY.md#the-link-to-the-phone)): the same frames on the unit's serial port, its window
  open while the cable is in, with no hold at the unit and no time limit; a window over Bluetooth
  ends as it comes. The page writes a new firmware over it too ([The flash](#the-flash)), from a
  phone as from a computer; tried on no phone yet.
- **The password is never sent:** each write carries a signature, an HMAC keyed by a key the page
  works out from the password, over a random number the unit gave and the data; the unit checks it.
  Someone listening hears the program but cannot change it, unless they listened while the password
  was set ([`FRAMES.md`](FRAMES.md#the-signature)). A unit as it comes has none: whoever opens the
  window at the unit sets it, and its first password. Phones with Bluetooth 4.0 serve; no pairing is
  needed.
- **Three wrong tries lock the window** for 10 minutes.
- **The page asks only when the person acts,** opening a screen or saving; it never refreshes by
  itself, so a page left lying goes quiet and the unit ends the connection
  ([`FRAMES.md`](FRAMES.md#the-window)).
- **The frames,** one transfer with the item named in its header, are in [`FRAMES.md`](FRAMES.md).

## The network

- **Two programs, each with Bluetooth LE:** Zigbee's, a sleepy end device on Nordic's ZBOSS, and
  Thread's with Matter, both kept in the RRAM and swapped by MCUboot at a change of network, the
  settings and the clock kept ([`BM20E.md`](BM20E.md#the-radio)). Bluetooth shares the radio with
  the network's stack, so that the phone reaches the unit while it stays on its network. Whether
  that draws more asleep than the network alone is **open**, measured on the first unit.
- **One network at a time:** Zigbee, Thread or a Bluetooth listener, never two;
  Bluetooth beside Zigbee or Thread serves only the phone's window and Matter's joining.
- **The program's room:** a slot of 896 kB, some 880 kB after MCUboot's header and trailer:
  Zigbee's program takes some 453 kB and 101 kB of the RAM's 510 kB, Thread's with Matter some
  749 kB and 200 kB, the USB cable's code in ([`BM20E.md`](BM20E.md#the-radio)).
- **A unit joined to no network** keeps its radio to the phone's window and draws as before.
- **On a Zigbee network the unit is a sleepy end device:** its radio is off between its own wakes;
  every 7.5 s, fixed in the firmware, it asks its parent, a mains-powered device of the network, for
  messages. A parent holds a message some 7.68 s (Silicon Labs, Zigbee, End Devices and Polling), so
  a message reaches the unit within seconds; whether ZBOSS also polls by itself is **open**. A
  parent drops a child silent for too long: the unit asks for 256 minutes (the end device timeout
  8); the timeout of the gateway used is **open**.
- **Empty cells do not take the unit off the network:** it sends no Zigbee leave, which would
  remove it and call for pairing again. Its last report says that it sleeps until the cells are
  changed ([The cells](#the-cells)), so that the gateway knows it went on purpose. The network's
  keys stay in the flash; after the cells are changed the unit rejoins by itself, without pairing.
  ZBOSS keeps them in its part of the RRAM ([The flash](#the-flash)); how the
  gateway used takes back a child silent for days is **open**. The phone needs no pairing
  ([The phone](#the-phone)), so a cell change leaves it as it was.

**What goes over the air:**

| over | what | for |
|---|---|---|
| Bluetooth LE | the unit's own service, its frames in [`FRAMES.md`](FRAMES.md) | the phone's page |
| Bluetooth LE | BTHome v2 in advertisements, not encrypted: the room's temperature, the set temperature, the humidity, the output, the cells' voltage and whether they are low (below) | a Bluetooth listener |
| Zigbee 3.0 | the clusters of the Zigbee Cluster Library a thermostat uses: Basic, Identify, Power Configuration (the cells), Temperature Measurement, Relative Humidity Measurement, Thermostat (the room's temperature, the set temperature as its occupied setpoint, written by the gateway in Z, its weekly schedule as Z, the limits, whether it heats or cools: the system mode Heat or Cool, 0x001C, the set temperature as the heating or the cooling setpoint, 0x0012 or 0x0011), Thermostat User Interface Configuration (°C or °F, the buttons' lock), Time (the gateway sets the clock and the time zone); On/Off as a client for direct binding | the gateway |
| Thread with Matter | Matter's clusters as Nordic's thermostat has them: Identify, Thermostat, Thermostat User Interface Configuration, Relative Humidity Measurement, Time Synchronization (the clock and the time zone), ICD Management for a sleepy device; On/Off as a client for direct binding ([`BM20E.md`](BM20E.md#the-radio)) | the gateway |

**The attributes** the firmware keeps, by the Zigbee Cluster Library, revision 6 (07-5123-06):

- **Thermostat** (6.3.2.2): the local temperature 0x0000 (0x8000 while none is read), the cooling or
  the heating setpoint 0x0011 or 0x0012 by the output, the lowest and the highest setpoint as the
  heating's limits 0x0015 and 0x0016 and as the cooling's 0x0017 and 0x0018 alike, the control
  sequence 0x001B fixed at 4, heating and cooling both, so that the gateway may write either system
  mode, the system mode 0x001C (Heat 4, Cool 3, the thermometer Off 0; the gateway writes only Heat
  or Cool), the week's start 0x0020, Monday, 254 weekly and 48 daily transitions 0x0021 and 0x0022,
  the programming operation mode 0x0025 (its bit 0 makes Z the program) and the running state 0x0029
  (bit 0 heats, bit 1 cools).
- **The hold** (6.3.2.2.3.4, 6.3.2.2.3.5): the setpoint's hold 0x0023 reads on while the function
  button's raise or a hold runs; written on, it holds the set temperature as it is, written off it
  ends either. Its duration 0x0024, in minutes, is the function button's hours, written in whole
  hours, 60 to 1440. The ZCL's hold with no duration lasts until the system mode changes; the unit's
  always has its hours. Matter's Thermostat carries the same two, TemperatureSetpointHold and
  TemperatureSetpointHoldDuration, and the running state, ThermostatRunningState
  ([`BM20E.md`](BM20E.md#the-radio)).
- **A holiday** has no attribute in the ZCL's Thermostat cluster, which names only an *Away or
  Vacation* day of the weekly schedule (table 6-37, bit 7). The gateway reads the holiday's
  temperature as the setpoint; whether it is to see a holiday or to start one is **open**.
- **The snowflake** has no attribute of its own in the ZCL: its temperature is the unoccupied
  heating setpoint 0x0014, which the gateway may write, and while the snowflake's mode holds the
  occupancy 0x0002 reads not occupied.
- **The commands** (6.3.2.3): Setpoint Raise/Lower moves the set temperature by its amount, in 0.1
  °C, where it names the setpoint in use or both, and is taken as a write of the setpoint is. The
  weekly schedule takes at most 10 transitions a command, each command replacing the days it names;
  a longer schedule goes in several commands, and how a second command for a day is told from a
  replacement the ZCL does not say: **open**.
- **Power Configuration** (3.3.2.2.3, 3.3.2.2.4): the cells' voltage at rest 0x0020, by 100 mV; what
  is left of them 0x0021, by half a per cent, in the steps of the display's cell: strong 100 %,
  medium 50 %, weak 10 %, empty or bad 0 %, the unit's own steps and not a measure of the charge;
  the size 0x0031, AA, and the quantity 0x0033, two; the alarm's state 0x003E, its bit 1 from weak
  down and its bit 0 too when the cells are empty or bad, the level below which the radio no longer
  runs.
- **The user interface** (6.6.2.2): the display mode and the keypad lockout, the numbers of the
  unit's own settings: 0 °C and 1 °F, as the ZCL has them; 0 free, 1 within limits, 2 locked, the
  lockout's levels being each device's own.
- **Time:** the clock and the time zone, whole hours only. **Temperature Measurement** from −40 to
  125 °C and **Relative Humidity** from 0 to 100 %, the sensor's ranges. **Basic:** the maker
  "Project-NIC", the model "NIC-Agni" and the power source 0x0007, 3, a battery. **Identify:** for
  the time the gateway gives, the whole picture is inverted every half second.
- **Not from the gateway:** the mode, the hysteresis, summer time and the open window, set at the
  unit and from the phone. The ZCL has no attribute for the unit's modes, for a hysteresis or for an
  open window, and carries summer time only as the dates of its start and its end, which a gateway
  writes anew each year (3.12.2.2.4), where the unit keeps the EU's rule by itself.

The radio carries Bluetooth LE and IEEE 802.15.4 alone: no Wi-Fi ([`WHY.md`](WHY.md)) and no
Z-Wave.

**The reports** are Zigbee's own: for each value the gateway sets the shortest and the longest time
between two reports and the change that sends one (Espressif, ESP Zigbee SDK, *ZCL General
Report*), such as the room's temperature once a minute for a boiler that controls itself. The
gateway notices a missing report: empty cells or a dead unit. The unit hands each value to its
stack whenever it changes, whoever changed it, at the unit, from the phone or from the gateway, and
at most once a reading.

- **The gateway's writes** are held to the column *from the gateway* of [the
  settings](#the-settings) and to each setting's range, as the menu's and the phone's are: a
  temperature is taken to its setting's step, the snowflake and the limits by 0.5 °C, and a value
  out of range is refused, so that the stack answers the gateway with an error. The set temperature
  is written only while Z is the program, on Thread T; the programming operation mode makes Z the
  program, its mode the program's. A schedule out of time order or out of 5 to 30 °C is refused
  whole.

- **A Bluetooth listener**, instead of Zigbee: the unit sends its readings in advertisements,
  which any listener hears without a connection, in the format BTHome v2, an open format that Home
  Assistant reads as it is (bthome.io, *BLE advertising in the BTHome v2 format*). The listener
  only reads: BTHome has no thermostat and nothing to write, and settings over Bluetooth come only
  from the phone. The unit advertises once a minute, and at once when the set temperature, the
  output or the cells' low changes; the readings change by a digit at almost every reading and go
  with the minute's advertisement. BTHome sets no time: its device byte says only whether a
  device sends regularly. Each advertisement goes out three times within a quarter of a second,
  and the packet's number tells a listener that the three are one; whether a listener that
  listens only part of the time hears them is **open**. While the phone's window is open the
  unit does not advertise to a listener. An advertisement a minute takes some 1.1–1.2 µA from the
  cells: the radio sending at 0 dBm, 5.0 mA typical (Nordic's datasheet v1.0, 11.2.1.6), for an
  assumed 2 ms an advertising event, and an assumed 4 ms of the processor for each
  ([`calc/out/numbers.md`](calc/out/numbers.md)).

  | bytes | what |
  |---|---|
  | `02 01 06` | the flags, as BTHome asks |
  | `16 16 D2 FC` | service data, 22 bytes, under BTHome's identifier 0xFCD2 |
  | `40` | BTHome's device byte: version 2, not encrypted, sent regularly |
  | `00`, one byte | the packet's number, one more with every change: news told from a repeat |
  | `02`, two bytes | the room's temperature, signed, by 0.01 °C |
  | `02`, two bytes | the set temperature, the same way |
  | `03`, two bytes | the humidity, by 0.01 % |
  | `0C`, two bytes | the cells' voltage at rest, in mV |
  | `10`, one byte | the output: 1 while the unit heats or cools |
  | `15`, one byte | the cells: 0 strong or medium, 1 weak, empty or bad |

  These are 26 of the 31 bytes an advertisement holds (Zephyr, `bluetooth/gap.h`), so the name does
  not go with them, and a listener knows the unit by its address. The values go in the rising order
  of their numbers and always in the same order, as BTHome asks. BTHome has no value for a set
  temperature, so it goes as a second temperature, and a listener tells the two apart only by their
  order. While the sensor gives no reading, the two temperatures and the humidity are left out. The
  cells' five states come down to BTHome's two, so the last report of empty cells says low, as a
  report of weak ones does. The advertisement is not encrypted ([`WHY.md`](WHY.md)): anyone within
  the radio's reach reads these values. BTHome's identifier is free to use for BTHome as bthome.io
  defines it (Allterco Robotics, *License Statement*, dated 10/05/2022).
- **Joining a network** is started only at the unit, by the menu's *Join*, where Zigbee or
  Thread is the network chosen; how the gateway's settings are secured is **open**. The unit looks
  on all the channels of 2.4 GHz and joins with Zigbee 3.0's default link key;
  an install code is **open**. On Thread, Matter's joining takes the setup code from the display,
  which stays until the unit is joined or Esc is pressed.
- **Leaving it:** the network set to another or to none, and a factory reset, take the unit off
  the network: the gateway is told by Zigbee's leave, the keys and the gateway's program are
  erased, and joining again is the menu's *Join*. A gateway that removes the unit does the same
  from its side. A unit reset with the front off sleeps with its radio off and leaves without
  telling the gateway.
- **The thermometer:** the output locked from the phone; the relay may be left unfitted. The cells
  are then checked under the radio's load instead of the coil's (**open**).
- **Direct binding** to a radiator valve, an electric heater or a relay, without the gateway: the
  unit sends On or Off to the devices bound to its On/Off client whenever its output switches, on
  Thread by Matter's binding; which devices take it, and which gateways write the binding, is
  **open**.
