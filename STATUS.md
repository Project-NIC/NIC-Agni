<div align="center">

# Status

**Concept 0.1:** the requirements, the principle and the parts chosen; no board drawn, no firmware,
no page, nothing built.

↑ [NIC-Agni](README.md)

</div>

---

Nothing is built and nothing has run on hardware, and the board is not drawn. How the unit works
is in [`PRINCIPLE.md`](PRINCIPLE.md).

## What is closed

- what the unit must do ([`REQUIREMENTS.md`](REQUIREMENTS.md)),
- how it works: the supply straight from the cells, the processor's day, the sensor, the relay and
  its bridge, the buttons and their rights, the safeguards against tricks, the phone and its
  password, the network and its reports ([`PRINCIPLE.md`](PRINCIPLE.md)),
- its parts: the processor in ST's module, its radio stack, the polarity guard, the relay, the
  relay's bridge, the sensor
  ([`PARTS.md`](PARTS.md)),
- the module's pads for a two-layer board: the LCD controller's lines on the outer row, the
  step-down converter running only with the radio, ST's errata on the crystal
  ([`PRINCIPLE.md`](PRINCIPLE.md)),
- the sums: the current drawn and the relay's coil ([`calc/out/numbers.md`](calc/out/numbers.md)).

## What is open

- **the parts still open** in [`PARTS.md`](PARTS.md): the display, a segment glass or a dot display;
  the backlight, the buttons, the lid switch, the filter capacitor,
- **the module, to read:** what the step-down converter saves at the cells' voltage and whether it
  wants 4.7 µF more outside (ST AN5246, AN5165); the range of the clock's calibration (RM0434); ST's
  errata in their current revision, ES0394 Rev 17,
- **the network:** which concurrent mode of ST's stack; how long one wake to the parent takes, from
  ST's figures (10 ms assumed in the sums); the parent's timeout of the gateway used; how joining is
  started at the unit and how the gateway's settings are secured; the Bluetooth listener's format,
  BTHome v2 a candidate,
- **direct binding** to a radiator valve or a relay: it depends on the valve,
- **the thermometer without the relay:** the cells checked under the radio's load instead of the
  coil's,
- **fresh lithium cells:** a Li-FeS2 cell stands at some 1.7–1.8 V with no load, so a fresh pair
  may sit at the processor's 3.6 V limit (its absolute maximum is 4.0 V, DS11929 table 20); the
  cell maker's sheet gives no figure,
- **the relay with fresh cells:** its sheet gives the operative range as class 2 of IEC 61810 and
  offers shorter pulses at higher voltages on request; until the maker answers, the coil is held
  at its rated voltage by PWM,
- **the polarity guard at the cells' end:** AO3401A is guaranteed from −2.5 V on its gate; at the
  cells' end, some −2.1 V, only its typical curve,
- **the insulation for 230 VAC** against IEC 60730-1,
- **the first pulse after a start:** how the firmware keeps a pulse that pulls the cells under the
  brown-out level from repeating at every start,
- **the pins,** for drawing the board,
- **the settings,** as one table in a region of the flash set apart for it: the clock's rules, the
  program, the temperatures, the second button, the buttons' rights, the network and its reports,
  the password's hash,
- **the boot log:** the last starts, as
  [`BOOTLOG.md`](https://github.com/Project-NIC/NIC-SDK/blob/main/BOOTLOG.md) of NIC-SDK has it,
- **the events' log:** its record, in
  [`MUF`](https://github.com/Project-NIC/NIC-SDK/blob/main/MUF.md),
- **the page's frames,** designed, shown byte by byte and agreed before any code,
- **the firmware and the page,**
- **the board and the box,** to be drawn,
- the operating temperature range.

## Awaiting measurement

What only a built unit can tell:

- how long a reading keeps the processor awake, at what clock, and what it draws,
- the cells' sag at their end while the relay is pulsed,
- the filter capacitor's leakage at the cells' voltage, after hours under voltage,
- the sensor's place in the box and the offset it needs,
- what the display and its backlight draw,
- what one wake to the parent draws on a network.

## What anyone can check

The pages cite their sources, so a reader with the datasheets can check any number, and
`tools/check.py` holds the links and the sums to each other. A wrong number, a misread datasheet or
a broken link goes into [Issues](https://github.com/Project-NIC/NIC-Agni/issues); a question, an
alternative or "we tried that and it failed" into
[Discussions](https://github.com/Project-NIC/NIC-Agni/discussions). How a change comes in is in
[`CONTRIBUTING.md`](CONTRIBUTING.md).
