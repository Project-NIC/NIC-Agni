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
| processor | **ST STM32WB55** in ST's module **STM32WB5MMG** | LGA86, 7.3 × 11 mm | the module: the processor with 1 MB of flash and 256 kB of RAM, its antenna and matching, the 32 MHz and 32 kHz crystals (the latter at 32.774 kHz, at the medium-high drive, 3.3) and the step-down converter inside; 68 GPIO; 1.71–3.6 V; −40 to 85 °C; Bluetooth LE 5.3, Zigbee 3.0 and OpenThread certified, static and dynamic concurrent modes; CE, UKCA, FCC, ISED, JRF, KC, NCC, and SRRC, ETA and NBTC on its revision X, the current one, which alone brings out PB0 and PB1 (table 6, table 1); a two-layer board reaches only the outer pads; no tracks to the module's right, a ground plane with vias every 2 mm (DS13252: the features, 6.2.3, 12). The processor: an LCD controller with its own step-up to 2.62–3.62 V, which wants a supply above 2.0 V (table 88, 3.7.2, 3.18); Stop 2 with the RTC 2.55 µA at 3.6 V, 25 °C, and 0.25 µA more for the crystal's medium-high drive (tables 43, 57); the LCD and the RTC run in Stop 2, any pin wakes it (tables 7, 8); BOR1: starts above 2.06–2.14 V, resets below 1.96–2.04 V, 1.1 µA (table 35); independent watchdog up to some 32 s (table 90); the radio only in the upper voltage range (table 7, note 3) | read — ST DS13252 Rev 8, ST DS11929 Rev 18, ST ES0394 (Rev 8; Rev 17 to confirm) |
| its radio stack | ST's **BLE_Zigbee_RFD**, dynamic or static concurrent mode, V1.25.0 | — | Bluetooth LE and a Zigbee end device in one firmware; on the 1 MB part from 0x0808C000 (dynamic) or 0x0808E000 (static), so 560 or 568 kB left for the program | read — ST, STM32WB5x Copro Wireless Binaries, release notes |
| polarity guard | **AOS AO3401A**, P-channel, JLCPCB C15127 (basic) | SOT-23 | −30 V; threshold −0.5 to −1.3 V; at most 85 mΩ at −2.5 V; its typical curve passes some 6 A at −2.0 V, so the cells' end, some −2.1 V on its gate, is no limit, though not a guaranteed figure | read — AOS, Rev 3.1, December 2023 |
| relay | **TE (Schrack) PE014F02** — PE, bistable, one coil, code F02, 9-1415389-1 | THT, 10 mm high | coil 2.2 V rated, sets and resets at 1.65 V, 22 Ω ±10 %, 220 mW; energized at least 20 ms, at most 1 min at a duty under 10 %; a changeover contact, 5 A at 250 VAC; 4000 Vrms between coil and contact, clearance and creepage 3.2/4 mm; its sheet names room thermostats and battery-powered controls | read — TE/Schrack PE bistable, Rev. 0717 |
| relay's bridge | **TI DRV8210**, without the P | SOT563 (DRL) | 1.65–11 V; high and low side together some 0.95 Ω in this package; asleep 1–55 nA typical at 5 V, entered by itself when both inputs are low; PWM on its two inputs; the freewheeling current recirculates through its own FETs and diodes, so no external diodes are needed (9.2); 0.1 µF on VM and bulk capacitance (6, 10.1) | read — TI SLVSFY8B |
| sensor | **Sensirion SHT45-AD1B**, temperature and humidity, I²C at 0x44 | DFN, 4 pins | the room's temperature to ±0.1 °C typical, ±0.3 °C at most from −40 to 90 °C; the humidity to ±1.0 % RH typical; 1.08–3.6 V; 0.08 µA idle, 320 µA typical and 500 µA at most while measuring; up within 1 ms, a measurement of medium repeatability within 4.5 ms; powered from a pin with its pull-ups, SCL and SDA held low while it is off (tables 1, 2, 4, 5; figure 13; 4.8) | read — Sensirion SHT4x datasheet V7.3, June 2026 |
| display | **open:** a segment LCD on the processor's LCD controller, or a dot display with its own controller | — | the content in [`PRINCIPLE.md`](PRINCIPLE.md#the-display); the menus | **open** — found so far: Good Display's e-paper GDEY0154D67 runs at 2.2–3.7 V, 0–50 °C, 1.5 mA while it refreshes (its sheet, Revision 1.0, 7-2); Sitronix's controller ST7567A at 2.0–3.6 V (V1.3, 13), its modules found at 2.7 V or more |
| backlight | optional; it follows the display | — | the display in the dark | **open** |
| buttons | the main button; up to six more, optional: the arrows up, down, left and right, Esc, the second | — | the menu where it is allowed; each on its own pin, no two on the same pin number | **open** |
| lid switch | a switch pressed by the cells' cover | — | resets the relay as the cover moves | **open** |
| filter capacitor | ceramic, on the cells' line beside the bridge: at least one **Samsung CL31A107MQHNNNE**, 100 µF, X5R, 6.3 V, JLCPCB C15008 (basic) | 1206 | the PWM's ripple and the radio's peaks; not the relay's 20 ms pulse, which the cells carry; some 50 µF left at 3 V | **open** — the leakage from a measurement. Samsung guarantees only the insulation resistance: 10 000 MΩ or 50 MΩ·µF, whichever is smaller, at the rated voltage after 60–120 s, so 0.5 MΩ for 100 µF (Samsung's specification); the 50 µF at 3 V is typical (Samsung's data sheet, version 5.0, DC bias). The current at 1 min is mostly absorption current, which falls 12 to 90 times by 1 h (Teverovsky, IEEE CPMT 2014, NASA NTRS 20140017067, VI and VII) |
| cells | two AA, alkaline, Li-FeS2 or NiMH | AA | — | — |
