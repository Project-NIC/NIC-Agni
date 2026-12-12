<div align="center">

# Why not

**So that nobody takes it up again without knowing.**

↑ [NIC-Agni](README.md)

</div>

---

Every figure names its maker's document.

## The link to the phone

- **Wi-Fi, and a web server in the unit** — Wi-Fi chips want some 3 V and tens to hundreds of mA;
  not for two AA cells over years.
- **Zigbee, Thread to the phone** — no phone has them; Zigbee serves the network instead
  ([`PRINCIPLE.md`](PRINCIPLE.md#the-network)).
- **NFC** — an iPhone reads NFC only through an app, and Web NFC exists only in Chrome on Android.
- **IP over Bluetooth LE** (IPSP, RFC 7668), so that the unit could serve its page — Android, iOS
  and Windows do not support it. The installed page does the same: the page lives in the phone,
  only the data go over the air.
- **Sharing the phone's internet over Bluetooth** — that is classic Bluetooth (PAN); the chip has
  Bluetooth LE alone.
- **A native app in a store** — Google Play asks a fee, and of a new personal account a closed test
  with 12 testers over 14 days, and a yearly update to a recent Android; outside the store, Android
  asks a verified developer from 2027. A page installed from the browser asks nothing of that.
- **An app for an older Android** — Bluetooth LE is in Android from 4.3, but an app means a store
  or a side-load; the page serves Android 6 and newer.
- **iPhone** — Safari has no Web Bluetooth; it is not served.
- **A keypad with a code for emergencies** — a code leaks; the emergency is the phone, the cells
  taken out (the emergency temperature) and the boiler's own jumper.

## The processor

- **The bare STM32WB55RG** — ST's module STM32WB5MMG carries the same processor with its antenna,
  its matching, both crystals and the radio's certificates (DS13252).
- **Nordic nRF54L15, TI CC2340, Silicon Labs BG22** — no LCD controller.
- **WCH CH592** — an LCD of 20 × 4, but its LCD pins share the debug and reset pins, its Bluetooth
  library is closed, and no step-up for the glass was found.
- **Renesas RA4W1** — its LCD drives 4 × 9 = 36 segments, and wants 2.5 V or more on the glass at a
  third of a bias (Renesas R01DS0359EJ0100, tables 1.13, 2.59).
- **Espressif** — the ESP32-H2 wants 3.0–3.6 V; the rest of the family some 3 V too, not every
  sheet read.
- **The 48-pin STM32WB55** — 4 × 13 = 52 segments (DS11929 table 2): enough for the content, no room
  for a clock; the 68-pin gives 4 × 28.

## The display

- **An external LCD driver** — NXP PCF8551 and PCF8553 have no charge pump, so the glass would get
  only the supply; NXP's parts with a pump (PCA8547, PCA9620) start at 2.5 V.
- **A graphic module, Newhaven NHD-C12832A1Z** — 2.7–3.3 V and 0.4 mA typical (Newhaven's sheet).
- **A glass driven by plain pins and resistors** — TI's note SDAA183 measures 3550 µA with the glass
  on at 3 V.

## The supply

- **A regulator** — every block works over the cells' range, and the brown-out reset stops the
  processor where the cells end. A buck to 1.8 V would have stopped the LCD's step-up, which wants
  more than 2.0 V; a buck-boost (TI TPS63900) was needed only while the cells were to run to 1.8 V;
  a linear regulator (TI TPS7A02) only adds its drop; TI TPS7A20 draws 6.5 µA on its own.
- **One 3.6 V lithium cell, Saft LS14250** — 3.67 V with no load, above the processor's 3.6 V, and
  35 mA continuous at most against the relay's pulse (Saft's sheet); not a cell found in every shop.
- **A diode against wrong polarity** — it loses its drop at the cells' end; the MOSFET loses
  almost nothing.
- **An inductor between the cells and the filter capacitor** — the capacitor with the cells' own
  resistance already filters the PWM's ripple; the relay's 20 ms pulse at the cells' end is direct
  current, where an inductor only adds its resistance; with the capacitor it makes a resonance to
  be damped and kept away from the PWM; the coil's own inductance keeps its current smooth.
- **A polymer or a hybrid polymer electrolytic as the filter capacitor** — it carries the relay's
  20 ms pulse no better than the ceramic: the largest found, TDK's B40910 at 1800 µF, would drop
  by 1.1 V under 100 mA. A polymer guarantees a large leakage: Panasonic's OS-CON 6SEP150M, 150 µF,
  6.3 V, at most 472 µA. A hybrid polymer is made from 16 or 25 V up and guarantees 0.01·C·U after
  2 minutes at its rated voltage (Panasonic ZA, TDK B40910).

## The relay

- **TE IM40, IM48** — signal relays, not for 230 VAC at 1–2 A.
- **Omron G6C with two coils** — the coil that rests sees the other's pulse turned round; a diode
  across it brakes the switching, a resistor small enough to guard a transistor brakes it too, a
  TVS was needed; 2000 VAC between coil and contact (Omron's G6C sheet).
- **Omron G6C with one coil, 3 V** — it sets at 2.1 V, so the cells would have ended at 2.3 V; 2000
  VAC between coil and contact.
- **A bridge of four MOSFETs** — the firmware alone would keep a leg from shorting the cells; the
  driver keeps it in silicon and sleeps by itself.
- **TI DRV8212** — the same family, pin for pin; 280 mΩ and 4 A, more than a 100 mA coil needs. It
  can take DRV8210's place if that is not to be had.

## The energy for the last pulse

- **A capacitor to reset the relay once the cells are gone** — a few millifarads at a low ESR and
  a leakage far below a microampere were not found. KEMET's FM0H103ZF, 10 mF: at most 300 Ω, and
  at most 15 µA 30 minutes after charging; the series' lowest ESR, FML0H333ZF, 33 mF: 6.5 Ω and
  50 µA (S6012_FM, table 1). The lid switch resets the relay while the cells are still in.

## The readings

- **A reading every second** — it would draw as much as the sleep itself; a room changes over
  minutes.
- **An NTC beside a 0.1 % resistor** — read as a ratio of the supply it needs no reference, but
  with a 10 kΩ NTC at ±1 % and B at ±1 % (Murata NCP15XH103F03RC, its sheet not read) the sums gave
  some 0.33 K at 20 °C at the worst, before the drop on the pin that powers it and the ADC's own
  errors. SHT45 holds ±0.3 °C at most and gives the humidity in the same reading, for some 0.2 µA
  (Sensirion SHT4x datasheet V7.3).
