<div align="center">

# The parts

**The parts against the requirements they meet.**

↑ [NIC-Agni](README.md)

</div>

---

Each part named against the requirement it meets. **Sheet:** where its figures were read (the
maker's document and its revision), or **to read** — nothing is built on a part whose sheet is not
read. The pins are **open**. Where JLCPCB's assembly is meant, a part of its basic library is
preferred.

## The unit

| block | part | package | meets | sheet |
|---|---|---|---|---|
| processor | **ST STM32WB55RG** | VFQFPN68, 8 × 8 mm | Bluetooth LE 5.4; supply 1.71–3.6 V (table 24); an LCD controller of 4 × 28 segments in this package, with its own step-up to 2.62–3.62 V, which wants a supply above 2.0 V (table 2, table 88, 3.7.2, 3.18); Stop 2 with the RTC 2.55 µA at 3.6 V, 25 °C (table 43); the LCD and the RTC run in Stop 2, any pin wakes it (tables 7, 8); BOR1: starts above 2.06–2.14 V, resets below 1.96–2.04 V, 1.1 µA (table 35); independent watchdog up to some 32 s (table 90); Bluetooth LE only in the upper voltage range (table 7, note 3) | read — ST DS11929 Rev 18 |
| its crystals | 32 MHz for the radio, 32.768 kHz for the clock | — | the radio's clock; the clock running in Stop 2 | **to read** — by their codes |
| its antenna and matching | **open** | — | 2.4 GHz | **to read** — ST AN5165 |
| polarity guard | **AOS AO3401A**, P-channel, JLCPCB C15127 (basic) | SOT-23 | −30 V; threshold −0.5 to −1.3 V; at most 85 mΩ at −2.5 V; its typical curve passes some 6 A at −2.0 V, so the cells' end, some −2.1 V on its gate, is no limit, though not a guaranteed figure | read — AOS, Rev 3.1, December 2023 |
| relay | **TE (Schrack) PE014F02** — PE, bistable, one coil, code F02, 9-1415389-1 | THT, 10 mm high | coil 2.2 V rated, sets and resets at 1.65 V, 22 Ω ±10 %, 220 mW; energized at least 20 ms, at most 1 min at a duty under 10 %; a changeover contact, 5 A at 250 VAC; 4000 Vrms between coil and contact, clearance and creepage 3.2/4 mm; its sheet names room thermostats and battery-powered controls | read — TE/Schrack PE bistable, Rev. 0717 |
| relay's bridge | **TI DRV8210**, without the P | SOT563 (DRL) | 1.65–11 V; high and low side together some 0.95 Ω in this package; asleep 1–55 nA typical at 5 V, entered by itself when both inputs are low; PWM on its two inputs; the freewheeling current recirculates through its own FETs and diodes, so no external diodes are needed (9.2); 0.1 µF on VM and bulk capacitance (6, 10.1) | read — TI SLVSFY8B |
| sensor | **Murata NCP15XH103F03RC**, NTC 10 kΩ ±1 %, B 3380 K ±1 % | 0402 | the room's temperature; no current between readings | **to read** — the figures here are to be confirmed in Murata's sheet |
| its reference | a 10 kΩ resistor, 0.1 % | 0402 | the divider's other half | — |
| display | a segment LCD, transflective, 4 commons, up to 28 segments | — | the content in [`PRINCIPLE.md`](PRINCIPLE.md#the-display) | **open** — a glass to find, or to have made |
| backlight | a white LED and its driver, optional | — | the display in the dark | **open** |
| buttons | the main button; the second, optional | — | — | **open** |
| lid switch | a switch pressed by the cells' cover | — | resets the relay as the cover moves | **open** |
| filter capacitor | ceramic, on the cells' line beside the bridge: at least one **Samsung CL31A107MQHNNNE**, 100 µF, X5R, 6.3 V, JLCPCB C15008 (basic) | 1206 | the PWM's ripple and the radio's peaks; not the relay's 20 ms pulse, which the cells carry; some 50 µF left at 3 V | **open** — the leakage from a measurement. Samsung guarantees only the insulation resistance: 10 000 MΩ or 50 MΩ·µF, whichever is smaller, at the rated voltage after 60–120 s, so 0.5 MΩ for 100 µF (Samsung's specification); the 50 µF at 3 V is typical (Samsung's data sheet, version 5.0, DC bias). The current at 1 min is mostly absorption current, which falls 12 to 90 times by 1 h (Teverovsky, IEEE CPMT 2014, NASA NTRS 20140017067, VI and VII) |
| cells | two AA, alkaline, Li-FeS2 or NiMH | AA | — | — |
