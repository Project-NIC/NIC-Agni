<div align="center">

# Why not

**The graveyard: what was weighed and set aside, and why.**

↑ [NIC-Agni](README.md)

</div>

---

Every figure names its maker's document.

## The link to the phone

- **Wi-Fi, and a web server in the unit** — on cells, what Wi-Fi costs is listening, not reaching
  through walls. With Wi-Fi 6's agreed wake times (TWT), Nordic's nRF7002 averages 18.2 µA when it
  wakes once a day and 29.5 µA once a minute; asking every 10 s, as Zigbee asks every 7.5 s, works
  out at some 86 µA, against 4.4 µA on the rail for all of the unit's asking over Zigbee
  (`calc/out/numbers.md`). Listening to the router's beacons instead takes 0.34 to 3.47 mA (Nordic,
  nRF7002 Product Specification, the electrical specification). The saving is also the router's
  to give: it sets the channel, the beacons, the security and whether it offers TWT at all, which a
  unit cannot count on in a home, while a Zigbee or Thread parent holds a sleeping device's
  messages by IEEE 802.15.4 itself, every one alike. The Wi-Fi made for cells, HaLow (IEEE
  802.11ah, below 1 GHz), wants its own access point: one more box beside the router, as a Zigbee
  gateway is. A Wi-Fi chip fitted and kept off would cost only its own sleep current, not read; it
  would suit a special version alone, and none is planned.
- **Zigbee, Thread to the phone** — no phone found has Zigbee, and only some have a Thread radio,
  such as Apple's iPhone 15 Pro (Apple's list of its technical specifications); a web page reaches
  neither. They serve the network instead ([`PRINCIPLE.md`](PRINCIPLE.md#the-network)).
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
- **A keypad with a code for emergencies** — a code leaks; the emergency is the phone and the
  boiler's own jumper.
- **The USB cable for the firmware alone** — the same frames on it cost only the port, and they
  serve a computer without Bluetooth, or a unit whose Bluetooth fails, as Bluetooth would.
- **The frames on the cable after a byte of their length** — one byte lost or added puts every
  frame after it out of step until a pause; SLIP finds the next frame by its 0xC0.
- **MCUboot's recovery entered by a boot mode kept in the RAM** (`BOOT_SERIAL_BOOT_MODE`) — the
  unit would stay in the loader until a program came or the power went; with the wait of 3 s at a
  start with the cable in, a restart into the loader that no page follows is the thermostat again
  in 3 s.
- **The program restarting the unit as the cable comes** — the cable lies behind the cells'
  cover, where the unit sleeps in System OFF, and its VBUS wakes the processor by itself, as a
  start (Nordic's datasheet v1.0, 5.2).
- **Google's web-serial-polyfill in the page** — it drives a CDC ACM port over WebUSB as the page
  wants, but under Apache 2.0 beside the page's MIT licence and in 18 kB for more than the unit's
  one port asks; the page takes its steps in its own few lines (`page/usbserial.js`).
- **Chrome's own Web Serial on an Android phone** — from Chrome 138 to 147 it reached Bluetooth's
  serial ports alone (Chromium, *Intent to Ship: Web serial over Bluetooth on Android*), from 148
  USB's too (MDN's browser-compat-data, `api/Serial.json`), on Android 17 and with only the ports a
  phone's maker exposes (Chromium, *Intent to Ship: Web Serial API on Android*). WebUSB reaches
  the port on any phone that has it, from Chrome 61.
- **A program over Bluetooth** — both slots hold a program, so a new one would go into the other
  network's slot and that program would be sent again after it, two uploads with the other
  network missing between them; the cable is enough. The unit is still set over Bluetooth.

## The processor

The processors below were weighed while the display was to be a segment glass on the processor's
own LCD controller.

- **ST's modules STM32WB5MMG and STM32WBA5MMG, beside the BM20E** — the board took any of the
  three, ST's with Bluetooth and Zigbee alone; one design is kept, the BM20E's, which carries
  Zigbee, and Thread with Matter, which ST gives for neither (below, *Thread with Matter on the
  WBA5MMG*). The entries below that name ST were weighed for its modules.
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
- **Thread instead of Zigbee, beside Bluetooth** — ST's binaries for the WB55 carry Thread beside
  Bluetooth only as a Full Thread Device, BLE_Thread_dynamic and BLE_Thread_static; a sleepy Thread
  device, Thread_MTD, runs without Bluetooth (ST, STM32WB5x Copro Wireless Binaries, release notes,
  V1.25.0). No binary carries Bluetooth, Zigbee and Thread together.
- **Bluetooth with ST's bare 802.15.4, Thread in the program** — BLE_Mac_802_15_4 runs the two only
  one at a time, switched by the program (ST's wiki, *STM32WB-WBA Zigbee-BLE concurrent mode*; ST's
  community: no dynamic mode for Bluetooth with the MAC), and it gives a MAC, while OpenThread wants
  a bare radio beneath its own MAC (openthread.io, *Implement Platform Abstraction Layer APIs*).

## The display

- **AOS AO3401A as the display's switch** — its lowest threshold, 0.5 V, lets 1 MΩ at most hold
  its gate against the leakage, 3.3 µA all the time the display is on (Rev 3.1); HL3401A's 0.7 V
  lets 1.5 MΩ, 2.2 µA. At the cells' divider HL3401A gives the same figures as it, so the board
  carries the one type.
- **LRC LBSS84LT1G as the display's switch** — its gate leaks 10 nA at most and its lowest
  threshold is 0.8 V, but its resistance on is given at 5 V on the gate alone, 10 Ω (Rev A).
- **The display fed from a pin, no switch** — no resistor and no steady draw, but Kyocera gives
  the panel's current as an average alone, not its peak while it is written
  (TQ3C-8EAF0-E1YCA08-00, 6-1).
- **A second switch behind the first** — what draws is the resistor that holds a gate off, not
  the MOSFET, and one switch has one; a switch for several branches saves only where several are
  switched, and the display is the one branch that is.
- **A light that blinks at each wake** — in a box closed tight it would want a window of its own,
  and it is lost in daylight; the display's blink is seen through the same glass.
- **A segment glass on the processor's LCD controller** — no glass with the content was found in
  stock, and a glass made to order is a custom part.
- **E-paper** — the panels found work from 0 to 50 °C, such as Good Display's GDEY0154D67 (its
  sheet, Revision 1.0, 7-2). Its GDEM0154D67WT works from −25 to 50 °C, but its refresh is given
  only at +25 °C, and it draws 3.2 mA typical at −15 °C (its sheet, Revision 1.0).
- **A graphic STN module with its charge pump** — Newhaven's NHD-C12865AR, NHD-C12864WC,
  NHD-C12864WO, NHD-C128128BZ, NHD-C160100DiZ and NHD-C12864KGZ draw 0.1–2 mA (Newhaven's
  sheets): always showing, some 14 Ah a year at 1 mA. The NHD-C12864KGZ, lit, would want the
  display dark between presses and the rail at 3.0 V, its supply's top being 3.3 V; Sitronix's
  controller ST7567A works at 2.0–3.6 V (V1.3, 13), its modules found at 2.7 V or more.
- **Sharp's memory LCDs** — LS013B7DH03 is 1.28" and has −20 °C at the edge of its range
  (Application Information, p. 5); LS022B7DH03 works from −15 °C (LD-2022Z02A); LS018B7DH02 wants
  5 V (LD-29604).
- **JDI's memory LCDs** — LPM013M126C draws 105 µW at most (Ver.03), the Kyocera some 23 µW;
  LPM027M128C is no longer made.
- **Azumo's light for the Kyocera** — found only in its development kit 13262-01_A1, with a board,
  some $315.
- **A constant-current driver for the front light** — it would hold the current against each
  LED's voltage and the cold, but a resistor and a MOSFET are simpler, hardly fail, and off draw no
  more by the sheets: TI LM27951, a 3/2× pump, 1 µA at most off and 1.9 mA of its own lit
  (SNVS416C, 6.5); Maxim MAX1573, 10 µA at most off (19-2847 Rev 2), and MAX1570, 5 µA
  (19-2526 Rev 1); ISSI IS31FL3190 on I²C, 2.5 µA (Rev. B); TI LM2755, 9.5 µA (SNVS433D); Awinic
  AW9364, 330 µA of its own lit, typical (V2.4). Boost converters as current sources, TI TPS61040
  and the like, suit LEDs in series.
- **A PTC as the LED's resistor** — falling in the cold, it makes up for part of the LED's rising
  voltage, but with some 0.4 V across it and 0.35–0.45 %/K (Vishay PTS, platinum, IEC 60751;
  KOA LT73, up to 4500 ppm/K) only a third: some 6.5 mA instead of 5.1 mA at −20 °C for a sample
  LED (OSRAM LW L28G) given 10 mA at 25 °C, and nothing of the spread between LEDs. The PTS gives
  no power rating.
- **The front light's duty from the sensor's temperature, a table of its brightness** — the
  brightness is one number set by hand, followed by the room's light where *dynamic* is on; its
  resistance holds the current.
- **An external LCD driver** — NXP PCF8551 and PCF8553 have no charge pump, so the glass would get
  only the supply; NXP's parts with a pump (PCA8547, PCA9620) start at 2.5 V.
- **A graphic module, Newhaven NHD-C12832A1Z** — 2.7–3.3 V and 0.4 mA typical (Newhaven's sheet).
- **A glass driven by plain pins and resistors** — TI's note SDAA183 measures 3550 µA with the glass
  on at 3 V.

## The supply

- **The converter without an input limit** — its switch then peaks at 1.33–1.6 A and its inductor
  must saturate at 2 A or more (SLVSET3D 6.3, 6.5); at 100 mA it needs 1 A, spares the cells a rush
  at start, and the loads, kept apart, stay near half of it. The next step up is no limit: there is
  no 150 mA.
- **A 22 µF in 0603 at the converter's output** — at 3.3 V a 0603 keeps too little of its value; a
  1206 keeps 17.7 µF, so one part serves.
- **A pull-up of 3.3 kΩ on the lid switch** — 1.0 mA, the least load of its gold contacts (Omron
  D2F), all the while the front is off, would empty the rail's capacitors meant to carry the unit
  through a change of cells; the changeover through 330 Ω with 10 nF draws nothing.
- **The cells straight on every block** — the display wants 3.0–3.6 V and a high above 0.75 of its
  supply (Kyocera TQ3C-8EAF0-E1YCA08-00, 6-1); the cells give 2.1–3.6 V.
- **The module at 1.8 V, the display on a 3.3 V of its own** — a second converter and a translator
  for the display's lines. Weighed for ST's module, whose step-down converter must be in bypass
  below 1.95 V (DS11929 table 24, note 2), its radio then drawing 9.2 mA against 4.5 mA (table
  33): on a network some 3 µA more from the cells than everything on 3.3 V, 34 against 31 µA by
  the sums then; not weighed again for the BM20E.
- **The module's 130 mA as its peak** — it is what its supply pins may take (DS11929 table 21), not
  what it draws; the peak takes the processor in range 1 and the radio sending instead, with the
  coil kept apart.
- **A linear regulator** — it cannot make 3.3 V from cells below it (TI TPS7A02); TI TPS7A20 draws
  6.5 µA on its own.
- **The brown-out reset at BOR1** — the converter's lockout stops the rail where the cells end;
  BOR1 would add 1.1 µA (DS11929 table 35).
- **One 3.6 V lithium cell, Saft LS14250** — 35 mA continuous at most against the relay's pulse
  (Saft's sheet); not a cell found in every shop.
- **A diode against wrong polarity** — it loses its drop at the cells' end; the MOSFET loses
  almost nothing.
- **A diode alone from USB** — USB's 5 V would flow through the polarity guard into the cells,
  its channel conducting both ways while its gate is at ground; cells that are not rechargeable
  must not be charged. Its gate on USB's 5 V shuts it.
- **100 kΩ from the guard's gate to ground** — with the 4.7 µF at the processor's VBUS the gate
  would take over a second to fall once the cable is out, the unit living on the guard's diode
  meanwhile; 10 kΩ take some 0.15 s, and their 0.5 mA are USB's.
- **A Schottky as D1** — its smaller drop is not needed, the converter taking anything from
  1.8 V; its reverse current, which flows through the guard's 10 kΩ all the time the cable is
  out, is larger than a silicon rectifier's.
- **A regulator from USB onto 3.3 V** — two supplies on one rail: TI does not say whether the
  converter's output passes current back to its input, and so to the cells, and the relay's
  bridge, on the cells' line, would get nothing from USB. One diode onto the cells' line feeds
  both, the converter taking up to 5.5 V. Nor is a regulator for 20 V wanted: USB-C gives 5 V
  unless the device agrees on more by USB Power Delivery, and the unit does not.
- **A TVS of 12 V on VBUS, SMF12A** — it breaks down at 13.3–14.7 V, where the processor's VBUS
  takes 6.0 V at most (Nordic's datasheet v1.0, table 93) and the converter 5.5 V; the SMF5.0A of
  the same series breaks down at 6.4–7 V (Hongjiacheng SMF Rev 2.2).
- **Nexperia PRTR5V0U2X on D+ and D−** — it would do as well; the H5VUT2U is a preferred part at
  JLCPCB, which spares a fee.
- **AOS AO3401A as the polarity guard** — it is guaranteed from −2.5 V on its gate alone (Rev 3.1),
  and at the cells' end the gate gets some −2.1 V; HL2305 is guaranteed at −1.8 V.
- **An inductor between the cells and the filter capacitor** — the capacitor with the cells' own
  resistance already filters the PWM's ripple; the relay's 20 ms pulse at the cells' end is direct
  current, where an inductor only adds its resistance; with the capacitor it makes a resonance to
  be damped and kept away from the PWM; the coil's own inductance keeps its current smooth.
- **One Samsung CL31A107MQHNNNE, 100 µF, 6.3 V, as the filter capacitor** — some 50 µF are left
  at 3 V (Samsung's data sheet, version 5.0, DC bias), and Samsung guarantees only 50 MΩ·µF, so
  0.5 MΩ for 100 µF at the rated voltage after 60–120 s, some 12.6 µA (Samsung's specification).
  Two of the 22 µF parts at the converter's input hold the PWM's ripple to some 21 mV, and the
  list has one part fewer.
- **A polymer or a hybrid polymer electrolytic as the filter capacitor** — it carries the relay's
  20 ms pulse no better than the ceramic: the largest found, TDK's B40910 at 1800 µF, would drop
  by 1.1 V under 100 mA. A polymer guarantees a large leakage: Panasonic's OS-CON 6SEP150M, 150 µF,
  6.3 V, at most 472 µA. A hybrid polymer is made from 16 or 25 V up and guarantees 0.01·C·U after
  2 minutes at its rated voltage (Panasonic ZA, TDK B40910).
- **A guard against two lithium-ion 14500 cells, 8.4 V** — no clamp fits under the converter's
  5.9 V (SLVSET3D 6.1) and leaks nothing at 3.6 V. By JLCPCB's catalogue, the makers' sheets not
  read: 5 V TVS diodes (SMAJ5.0A, SMBJ5.0A, SMF5.0A) leak 400–800 µA at 5 V; Brightking's
  P6SMB6.8CA leaks 1 µA at 5.8 V but breaks down only from 6.45 V; a 5.6 V Zener (BZT52C5V6)
  leaks 1 µA at 2 V already. JLCPCB's basic and preferred libraries hold no fuse, resettable or
  not. A label in the cells' bay says what goes in.
- **Analog Devices LTC3129, a buck-boost converter up to 15 V** — it starts at 2.25 V typical and
  2.42 V at most, and runs down to 1.92 V only once started, with a diode from its output to its
  supply (Linear Technology 3129fc, Electrical Characteristics), so half-spent cells of 2.1–2.4 V
  put in might not start it, where TPS63900 starts from 1.77 V. It takes 1.3 µA typical and
  2.0 µA at most asleep, against 1 µA at most, and some $9–12 at JLCPCB. The rest of the board
  would not take 8.4 V either: the cells' divider would put 4.2 V on the ADC's input.

## The cells

- **ST's processor's VBAT input and its own divider** — no part outside, but it is specified from
  1.55 to 3.6 V (DS11929 tables 24, 86), and two fresh lithium cells stand at some 3.65 V
  (Energizer L91GL0618, its pulse chart); its divider's ratio may also be off by ±10 %.
- **One MOSFET, its gate on an open-drain pin** — the pin would stand at the cells' voltage, above
  its own supply while they are fresh, where Nordic allows a pin 0.3 V above VDD at most (datasheet
  v1.0, table 94).
- **A 2N7002 at the gate of the divider's switch** — it is guaranteed to leak 80 nA where AO3400A
  gives 1 µA, a figure at 30 V alone, but its threshold reaches 2.5 V under the pin's 3.3 V and
  its resistance is given from 5 V on the gate (Changjing's sheet).
- **Bipolar transistors as the divider's switch** — their drop in saturation, tens of millivolts
  that move with the temperature, would sit in every reading.
- **A load switch or an analog switch** — JLCPCB's basic library has none, and each extended part
  costs a fee on a single piece.
- **A percentage of the cells** — it jumps with the load and the temperature; a state says what to
  do.
- **The dips in the flash** — a record at every pulse would push the events out of the log's 16 kB
  in a season of many switchings, the cells' states with them, which a restart takes back from it;
  the RAM holds the dips, and the flash only the starts, the events and the cells' own values.
- **A trend of the headroom, with the time left** — a line through the last days' headroom: a
  summer of test pulses alone draws it flat, and the winter's switchings deepen the dips only
  after, so it would promise months the cells do not have; with it went a line a day in the
  events' log. The headroom is judged at every pulse instead, against what the cells had when
  put in.
- **A dip learned from the first switching, with a margin** — the cells' own values are taken at
  the start's test, whatever the pulse, and a deeper dip shows as a smaller headroom anyway.
- **The cells' kind, chosen in the menu or learned** — each kind wanted its own voltages, few would
  set them, and neither the voltage at rest nor the resistance tells the kinds apart: a lithium
  cell past half its life holds some 1.55 V at 1 mA and 0.12 Ω (Energizer L91GL0618), as a fresh
  alkaline cell does, 1.6 V and 150–300 mΩ (Alkaline Handbook, 2018; EBC-1102Q). The headroom
  under the coil serves every kind.
- **A latch that holds the converter off while the cells are empty** — two MOSFETs and resistors
  of megaohms would hold it only against a leakage far below the 1 µA AOS guarantee, and one built
  against that guarantee takes a dozen parts; the processor's sleep and the events' log do the same.
  Nor would taking the cells out reset it: the capacitors on the cells' line would hold it for
  minutes.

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
- **Cooling by moving the wire to the contact that opens,** as cheap thermostats do — every off
  would become cooling on: the relay is reset when the lid opens, when the cells are empty, while
  the window is open or the output is off by hand, and at every start.

## The energy for the last pulse

- **A capacitor to reset the relay once the cells are gone** — a few millifarads at a low ESR and
  a leakage far below a microampere were not found. KEMET's FM0H103ZF, 10 mF: at most 300 Ω, and
  at most 15 µA 30 minutes after charging; the series' lowest ESR, FML0H333ZF, 33 mF: 6.5 Ω and
  50 µA (S6012_FM, table 1). The lid switch resets the relay while the cells are still in.

## The readings

- **A reading every second** — it would draw as much as the sleep itself; a room changes over
  minutes.
- **A reading once a minute, set in the menu** — it would save some 1 µA of the cells' 37 µA, and an
  open window wants frequent readings.
- **An NTC beside a 0.1 % resistor** — read as a ratio of the supply it needs no reference, but
  with a 10 kΩ NTC at ±1 % and B at ±1 % (Murata NCP15XH103F03RC, its sheet not read) the sums gave
  some 0.33 K at 20 °C at the worst, before the drop on the pin that powers it and the ADC's own
  errors. SHT45 holds ±0.3 °C at most and gives the humidity in the same reading, for some 0.2 µA
  (Sensirion SHT4x datasheet V7.3).
- **SHT45-AD1B, the sensor with its opening bare** — a unit may hang in a dusty room or a
  workshop; the AD1F's membrane keeps dust and liquid out and changes neither the part's size on
  the board nor its response time (SHT4x datasheet V7.3, 6.1, figure 16).

## The buttons

- **The buttons locked as it comes** — a unit at home would want a phone before its first use; they
  are free as it comes, and the phone or the gateway locks them where people would change the
  setting.
- **Arrows to the left and the right, and a main button that is also OK** — OK and Esc do what the
  side arrows would, and a button with two meanings confuses; four in a cross with Menu in the
  middle serve the menu and the week's program, each meaning the same everywhere.

## The program and the settings

- **A program of times and temperatures, by 10 minutes** — a change on a half hour, to the sun or
  to the moon, is set in a few presses and its day is read at a glance; two temperatures serve.
- **One's own programs as a grid of 48 half hours, a tick turned under a cursor** — every program
  is one record now, a time and what it sets, as the gateway's schedule comes, so one code runs
  them all; a change is set by its hour, its half hour and its sun or moon, and the day's bar still
  shows it.
- **Every program a week of its own** — a day's pattern is set once and named for the days that want
  it, as Salus's 091PRO does (its Quick Guide V02); the week is seven program numbers, read at a
  glance under the days.
- **A day copied to other days** — the days are chosen one by one or as 1–5, 6–7 and 1–7, and a
  program is named for them.
- **A fixed program from Friday 13:00 to Monday 7:00, Watts 760's fourth** — it is a week, not a
  day; where wanted it is built from one's own programs: the sun from 13:00 on Friday, the moon from
  7:00 on Monday, and a program without a change on the other days.
- **A holiday to a date of return** — a number of days is set in fewer presses, and the unit shows
  the day the program comes back.
- **A holiday at the moon's or the snowflake's temperature** — the moon's is a night's, and the
  snowflake's guards a unit switched off; a holiday has its own, 12 °C as it comes.
- **The function button's raise added to whatever the program sets** — the raise holds the set
  temperature, as the party mode of common thermostats and the ZCL's hold do; a change of the
  program would move a temperature just asked for.
- **Frost protection as a step of the grid** — a building lowered to frost for a night must be
  heated through again; the snowflake is a mode, all day.
- **An emergency temperature while the clock is not set** — a normal thermostat has none; the
  rail's capacitors keep the clock through a change of cells.
- **The cells' values, the dips kept and the wake to the parent as settings** — nobody tunes them;
  they are fixed in the firmware.
- **Reports by a threshold, a step and an *alive* time of the unit's own** — Zigbee's reporting
  does it, set by the gateway for each value.
- **A ceiling and a count a day for the function button** — the limits of the buttons' rights hold
  it.
- **The time zone by quarter hours** — whole hours, as clocks are set.
- **Control by PID in the unit** — a boiler that modulates knows its power and its water and
  controls itself; the unit gives it the room's temperature.
- **A program B from Bluetooth, as Z from Zigbee** — Bluetooth has no thermostat standard as Zigbee
  has: Matter uses Bluetooth only to commission a device (the Matter handbook, its connectivity),
  BTHome only broadcasts (its documentation); a Bluetooth gateway would speak only this unit's
  frames. The listener only reads.
- **The gateway setting the sun's and the moon's temperatures** — they belong to the programs set by
  hand; the gateway's own program is Z.
- **Z in each copy of the settings** — some 1.6 kB a copy, two to a page of the flash, so that
  every other change erases one; Z lives in RAM with a copy of the day.

## The network

- **BTHome's encryption** — AES-CCM with a key of 16 bytes shared beforehand; it adds a counter
  and a check of 4 bytes each, which makes the advertisement 34 bytes of 31, and the key would
  have to be put into the unit and into the listener. BTHome's own page says that most listeners,
  Home Assistant among them, take plain and encrypted messages alike without a check, and that
  the counter guards against a repeat only where the listener checks it (bthome.io, *Encryption*).
  The listener only reads, and nothing is set through it.
- **Zigbee and a Bluetooth listener at once** — nobody needs two networks; the unit is on one, and
  Bluetooth beside Zigbee serves only the phone's window.
- **ST's static concurrent mode** — it runs Bluetooth or Zigbee, one at a time, so Zigbee would stop
  for the phone's window and start again; the dynamic mode kept it on, for 8 kB of flash.
- **Thread with Matter on the WBA5MMG** — ST's Matter, X-CUBE-MATTER, is for the STM32WBA6 alone
  (WBA63, WBA64 and WBA65, 2 MB of flash and 512 kB of RAM), the WBA5 serving it only as Thread's
  radio co-processor (ST, X-CUBE-MATTER data brief Rev 4, as ST's pages give it); Nordic's Matter
  thermostat takes 162 kB of RAM on the nRF54LM20 (Nordic, nRF Connect SDK v3.4.2,
  `memory_usage.yaml`), more than the WBA5's 128 kB.
- **Zigbee and Thread in one program on the BM20E** — Nordic's Zigbee add-on and OpenThread both
  define the 802.15.4 driver's callbacks (`zb_nrf_transceiver.c`, `radio_nrf5.c`); two programs
  instead, swapped by MCUboot.
- **The other network's program loaded over Bluetooth at a change of network** — the BM20E's 2 MB
  holds both programs, and MCUboot swaps them without the phone.
- **Nordic's layout for Matter in the RRAM alone** — MCUboot there overwrites the second slot
  (`sysbuild_internal.conf`), where the other network's program waits.
- **Matter's update over the air** — it writes the second slot, where the other network's program
  waits.

## The alarms

- **The piezo straight on two pins** — its edges take 14 mA through the 470 Ω, against the 4 mA
  Nordic gives a pin of P1 at high drive (datasheet v1.0, 11.7.1); a larger resistor, some 1.6 kΩ,
  would cost some 2.4 dB of the tone.
- **Two CMOS gates as the piezo's driver** — they drive enough, 24 mA at 3 V, but TI gives the
  SN74LVC2G04 10 µA at most and no typical figure (SCES195O, 5.5), powered all the time, against the
  bridge's 55 nA asleep; none is in JLCPCB's basic library, while the bridge is the relay's type.
- **Murata PKLCS1212E4001-R1 as the alarm's piezo** — its sheet never read and no sealing found
  for it; Same Sky's CPT-1495CI-300 is sealed to IP67 and its sheet gives what it draws.
- **The front light off while an alarm rings** — someone at the unit when it rings must still hear
  and see it; the light gives 10 % instead, blinking as it comes, which also keeps it from drawing
  at its full with the piezo.
- **A sound, a volume and a snooze for each alarm** — one set serves both: most use one alarm.
- **The front light blinking with each beep** — two of the sounds have no pause and one beeps
  some 16 times a second; the light blinks by itself, 0.5 s lit and 0.5 s dark.
- **A silence for a holiday** — an alarm not wanted is switched off in its menu; two alarms and no
  more keep the firmware small.

## The insulation

- **IEC 60730-1, point by point** — not followed: the board is held no weaker than the relay, the
  box is of ABS, and the first unit is tried at 4 kV
  ([`PRINCIPLE.md`](PRINCIPLE.md#the-board)).
