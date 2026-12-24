<div align="center">

# The board

**The unit's one board: the schematic as nets, the values and the parts.**

↑ [NIC-Agni](README.md)

</div>

---

**One board carries everything** ([`PRINCIPLE.md`](PRINCIPLE.md#the-board)): the module, the
supply, the relay and its terminals, the display's connector, the two sensors, the buttons, the lid
switch, the alarm's piezo, the USB connector and the programmer's pads. The front light's
connector, its resistance and its MOSFET, the light sensor with its capacitor, and the DCF77
receiver's pads keep their places, not fitted. The schematic is written here as nets, part by part;
it is drawn in EasyEDA, and the drawing's netlist is held against this page. Why each part was
chosen is in [`PARTS.md`](PARTS.md), why each pin in [`BM20E.md`](BM20E.md#the-pins). A pin's
number is its maker's, from the sheet each section names.

## The nets

| net | what it is |
|---|---|
| BAT+ | the cells' plus at BT1, ahead of the polarity guard |
| VBAT | the cells' line behind the guard: the converter's input, the relay's bridge, the cells' divider; fed from USB through D1 while the cable is in |
| VBUS | USB's 5 V |
| VBUS_U1 | USB's 5 V at the module, behind R19 |
| +3V3 | the rail, the converter's output |
| +3V3_LCD | the display's supply, behind its switch |
| +3V3_SEN | the sensors' supply and their bus's pull-ups, from a pin |
| GND | the ground, one plane on the low-voltage side |
| COM, NO | the relay's contact, the 230 V side, beyond the slot (*K1*) |

Every other net is one line between a pin of the module and one part, named in its section.

## U1 — the module

**Fanstel's BM20E**, the nRF54LM20A, its pads and their names by Fanstel's BM20C Product
Specifications v1.00, pp. 10–12; the pins and what each carries by [`BM20E.md`](BM20E.md#the-pins).
Its antenna, ANT000, plugs into the module's u.FL connector, nothing on the board.

| pad | pin | net |
|---|---|---|
| B8, C7, C8 | VDD | +3V3 |
| A1, A9, B1, B7, B9, C1, D1, E1, F1, G1, H1, H8, J1, K1 | GND | GND |
| H7 | VBUS | VBUS_U1 |
| G6, G7 | D−, D+ | USB_DN, USB_DP, to J2 |
| G2 | reset | NRESET, to J5 |
| J3, K3 | SWDIO, SWDCLK | to J5 |
| K2, J2 | P3.10, P3.12 | RELAY_IN1, RELAY_IN2, to U3 |
| K8, J8 | P1.06, P1.27 | PIEZO_IN1, PIEZO_IN2, to U4 |
| K5 | P3.00 | LIGHT_PWM, to Q5's gate |
| J5 | P1.30 | LIGHT+, the front light's plus |
| K7 | P3.09 | DIV_ON, to Q4's gate |
| J7 | P1.00, AIN0 | DIV_MID, the divider's middle |
| K4, J4 | P1.12, P1.10 | DCF_T, DCF_PON, to J6 |
| D8, E8, F8 | P3.06, P1.25, P1.17 | LCD_VCOM, LCD_SCS, LCD_SCLK, to J3 |
| D9, E9, F9 | P0.05, P1.16, P1.18 | LCD_EN to Q2's gate; LCD_SI, LCD_RST to J3 |
| C9, A7 | P3.07, P3.03 | SDA, SCL |
| A8 | P1.02 | +3V3_SEN |
| G8, G9, H9, K9, J9 | P1.08, P1.19, P1.09, P1.31, P1.26 | BTN_MENU, BTN_UP, BTN_DOWN, BTN_ESC, BTN_OK |
| A5, A6 | P0.00, P0.02 | BTN_FN, BTN_RESET |
| A3 | P0.06 | LID |
| A2 | — | open: VDD-PA on Fanstel's variants with an amplifier alone |
| the rest | — | open, as [`BM20E.md`](BM20E.md#the-pins) leaves them free |

The buttons' order is the firmware's (`firmware/port/bm20e/port.c`). The module has no supply
capacitors of its own: the rail's C4 and C5 stand at its VDD pads (*The supply*).

## The supply

**BT1 to BT3, the cells' contacts,** Keystone's plates for molded cases, two AA side by side in
series (Keystone's catalogue K75, p. 18): each stands on the board, its tab soldered through it,
and the box's bay is put over them, its slots holding the plates against the springs. No holder on
the board. **BT1, the 5223,** the plus button, its tab on BAT+; **BT2, the 5201,** the minus
spring, its tab on GND; both at one end of the bay. **BT3, the 5210 or the 5211,** the same with
its tab on the left or the right, a spring and a button on one plate, joins the two cells at the
other end; its tab on a pad joined to nothing, there to hold it. BT1 and BT2 stand side by side,
their centres 14.0 mm apart as BT3's spring and button, and BT3 56.9 mm from them, plate to plate
(K75, p. 42, figure 5, Keystone's pairing of the three).

**Q1, the polarity guard,** HONGJIACHENG HL2305, P-channel: its drain on BAT+, its source on
VBAT, its gate on VBUS; **R1, 10 kΩ,** from VBUS to GND. With the cable out the gate is at ground
and the guard conducts; with it in the gate stands at 5 V and the guard is shut, so USB never
charges the cells ([`PARTS.md`](PARTS.md)). As the cable goes out R1 empties C14 too (*J2*), in some
0.15 s, and the guard opens.

**D1, MDD M7,** its anode on VBUS, its cathode on VBAT: the unit runs from USB, cells in or not.

**U2, the converter,** TI's TPS63900DSKR, WSON-10 of 2.5 × 2.5 mm with a thermal pad; its pins by
SLVSET3D, table 5-1. EN, SEL and the CFG pins are never left open (table 5-1). SEL high selects the
output CFG1 and CFG2 set: 3.3 V with the input limited to 100 mA (table 7-2 and its note;
[`PARTS.md`](PARTS.md)). EN on VBAT, high from 1.2 V (6.5): the converter starts by its own
threshold, 1.73–1.77 V.

| pin | name | net |
|---|---|---|
| 1 | EN | VBAT |
| 2 | SEL | VBAT |
| 3 | CFG1 | through **R2, 33 kΩ,** and **R3, 3.3 kΩ,** in series to GND: 36.3 kΩ for 36.5 kΩ |
| 4 | CFG2 | through **R4, 510 Ω,** to GND, for 511 Ω |
| 5 | CFG3 | GND |
| 6 | VOUT | +3V3: **C2, 22 µF,** and **C3, 100 nF** |
| 7 | LX2 | **L1, 2.2 µH,** its second end |
| 8 | GND | GND |
| 9 | LX1 | L1, its first end |
| 10 | VIN | VBAT: **C1, 22 µF** |
| pad | — | GND |

**C4 and C5, 100 µF each,** on +3V3 at U1's VDD pads: they hold the processor asleep through a
change of cells ([`PARTS.md`](PARTS.md)).

## J2 — USB

**HRO's TYPE-C-31-M-12**, USB-C of 16 pins, behind the cells' cover; its pins by HRO's drawing
TYPE-C-31-M-12, its pin table, as the USB Type-C specification names them.

| pin | name | net |
|---|---|---|
| A4, A9, B4, B9 | VBUS | VBUS |
| A1, A12, B1, B12 | GND | GND |
| A5 | CC1 | through **R5, 5.1 kΩ,** to GND |
| B5 | CC2 | through **R6, 5.1 kΩ,** to GND |
| A6, B6 | D+ | USB_DP |
| A7, B7 | D− | USB_DN |
| A8, B8 | SBU1, SBU2 | open |
| shell | — | GND |

**D2, SMF5.0A,** its cathode on VBUS, its anode on GND; **D3, H5VUT2U:** pin 1 on USB_DP, 2 on
USB_DN, 3 on GND. Both at the connector, before the lines run on to U1 ([`PARTS.md`](PARTS.md)).

**R19, 2.2 Ω,** from VBUS to VBUS_U1, and **C14, 4.7 µF,** from VBUS_U1 to GND at U1's H7: the
processor's USB supply as Nordic's reference circuit has it (nRF54LM20A datasheet v1.0, figure 189,
table 88), not inside the module, as Fanstel draws both beside it (BM20C Product Specifications
v1.00, p. 23). D+ and D− go straight: Nordic wants no resistors in series there (8.27.1), though
Fanstel's evaluation board has 33 Ω in each.

## K1, U3 and J1 — the relay

**K1, TE's PE014F02,** bistable with one coil, a changeover contact; its pins by TE's PE bistable
sheet, *PCB layout / terminal assignment* (S0176-BB): A1 and A2 the coil, 11 the common, 14 the
contact that makes, 12 the one that breaks. Coil code F: A1 plus sets it, closing 11 to 14; A2 plus
resets it (*Coils – operation*). **The boiler's wires on 11 and 14**, the contact that closes for
heat ([`PRINCIPLE.md`](PRINCIPLE.md#the-relay)); 12 open.

**U3, TI's DRV8210DRLR,** the coil's bridge, SOT-563; its pins by SLVSFY8B, table 6-1. IN1 high
and IN2 low drive OUT1 high (table 8-3), and the firmware sets the relay so
(`firmware/port/bm20e/port.c`): OUT1 on A1.

| pin | name | net |
|---|---|---|
| 1 | IN1 | RELAY_IN1 |
| 2 | IN2 | RELAY_IN2 |
| 3 | GND | GND |
| 4 | OUT2 | K1 A2 |
| 5 | VM | VBAT: **C8, 100 nF,** at the pin; **C6 and C7, 22 µF each**, beside it |
| 6 | OUT1 | K1 A1 |

**J1, KF301-5.0-2P,** two screw terminals at 5 mm: pin 1 on K1's 11 (COM), pin 2 on K1's 14 (NO).
K1's 11, 12 and 14, J1 and their tracks lie beyond the slot of 2 mm, every other part on this
side ([`PRINCIPLE.md`](PRINCIPLE.md#the-board)).

## J3 and Q2 — the display

**J3, Kyocera's 04 6824 610 000 846+,** an FPC connector of 10 contacts at 0.4 mm, right angle,
contacts above and below, for the display's FPC of 0.3 mm (Kyocera's TN0227ANVNANN-GN00 sheet
TQ3C-8EAF0-E1YCA08-00, *13. Outline Drawing*, drawing 121A9030000). The display's contacts by the
same sheet, *8. Interface Signals*:

| pin | name | net |
|---|---|---|
| 1, 9 | VDD | +3V3_LCD: **C12, 100 nF** |
| 2, 8 | VSS | GND |
| 3 | SCLK | LCD_SCLK |
| 4 | SCS | LCD_SCS |
| 5 | SI | LCD_SI |
| 6 | RST | LCD_RST |
| 7 | VCOM | LCD_VCOM |
| 10 | NC | open |

**Q2, Hongjiacheng HL3401A,** P-channel: its source on +3V3, its drain on +3V3_LCD, its gate on
LCD_EN; **R7, 1.5 MΩ,** from the gate to +3V3, which holds the display off while the pin floats.

## U5 and U6 — the sensors

**U5, Sensirion's SHT45-AD1F-R2,** DFN-4 with its membrane; its pins by the SHT4x datasheet V7.3,
5.4: 1 SDA, 2 SCL, 3 VDD on +3V3_SEN with **C10, 100 nF**, 4 VSS on GND. The die pad is joined to
no pin and is not soldered, nor copper laid under it, as Sensirion advises (5.3).

**U6, TI's OPT3001DNPR,** USON-6; its pins by SBOS681C, *Pin Functions*: 1 VDD on +3V3_SEN with
**C11, 100 nF**, 2 ADDR on +3V3_SEN for the address 0x45 (table 1), 3 GND, 4 SCL, 5 INT open,
6 SDA; its thermal pad on GND (10.1).

**R17 and R18, 10 kΩ each,** SDA and SCL to +3V3_SEN: TI's typical value (8.1.1), well above the
SHT45's least, 390 Ω (table 4). The bus is up only while the pin powers both sensors
([`PRINCIPLE.md`](PRINCIPLE.md#the-sensor)).

## Q3 and Q4 — the cells' divider

**Q3, Hongjiacheng HL3401A,** P-channel: its source on VBAT, its drain on DIV_TOP, its gate on
DIV_G, with **R8, 100 kΩ,** from DIV_G to VBAT. **Q4, AOS AO3400A,** N-channel: its drain on
DIV_G, its source on GND, its gate on DIV_ON, with **R9, 100 kΩ,** from DIV_ON to GND. **R10,
10 kΩ,** from DIV_TOP to DIV_MID and **R11, 10 kΩ,** from DIV_MID to GND: half the cells' voltage
to AIN0 while DIV_ON is high, nothing drawn while it is low ([`PARTS.md`](PARTS.md)).

## J4 and Q5 — the front light, not fitted

**J4, JST's SM02B-SRSS-TB,** two pins at 1.0 mm: pin 1 the light's plus on LIGHT+, pin 2 its minus
on LIGHT−. **R13 and R14**, the light's resistance in parallel, from +3V3 to LIGHT+, their values
those the light fitted wants ([`PRINCIPLE.md`](PRINCIPLE.md#the-display)). **Q5, AOS AO3400A,**
N-channel: its drain on LIGHT−, its source on GND, its gate on LIGHT_PWM, with **R12, 100 kΩ,**
from the gate to GND. LIGHT+ goes to P1.30 as well, which finds the resistance fitted.

## U4 and LS1 — the alarm

**U4, TI's DRV8210DRLR,** the relay's type, its pins as U3's: 1 IN1 on PIEZO_IN1, 2 IN2 on
PIEZO_IN2, 3 GND, 4 OUT2 on LS1's second lead, 5 VM on +3V3 with **C9, 100 nF**, 6 OUT1 through
**R15, 470 Ω,** to LS1's first lead.

**LS1, Same Sky's CPT-1495CI-300,** a passive piezo, through-hole, soldered by hand.

## The buttons and the lid switch

**SW1 to SW7, XKB's TS-1187A-B-A-B**, each between its net and GND, the processor's pull-ups on:
SW1 Menu on BTN_MENU, SW2 up on BTN_UP, SW3 down on BTN_DOWN, SW4 Esc on BTN_ESC, SW5 OK on BTN_OK,
SW6 the function button on BTN_FN, SW7 the reset button, behind the cells' cover, on BTN_RESET.

**SW8, Omron's D2F-01L,** the lid switch, through-hole: its normally closed contact on GND, its
normally open contact on +3V3, its common through **R16, 330 Ω,** to LID, and **C13, 10 nF,**
from LID to GND (Omron's B036-E1-12, *Contact Form*; [`PRINCIPLE.md`](PRINCIPLE.md#the-board)).

## J5 and J6 — the pads

**J5, Tag-Connect's TC2030-NL footprint,** for the first firmware: 1 +3V3, 2 SWDIO, 3 NRESET,
4 SWDCLK, 5 GND, 6 open (Tag-Connect's TC2030-CTX sheet).

**J6, the DCF77 receiver's four pads,** not fitted: VCC on +3V3, GND, T on DCF_T, PON on DCF_PON.
Their pitch and place wait for the module ([`PARTS.md`](PARTS.md)).

## The bill of materials

At JLCPCB: *basic*, *preferred* (extended, no feeder's fee) or *extended*; *by hand* is soldered
after assembly; *n.f.* is not fitted, its pads kept. The codes and the libraries are JLCPCB's
catalogue's on 21 and 24 December 2026.

| ref | part | value | package | at JLCPCB |
|---|---|---|---|---|
| U1 | Fanstel BM20E | the nRF54LM20A module | LGA, 10 × 15 mm | Fanstel |
| U2 | TI TPS63900DSKR | buck-boost, 3.3 V | WSON-10, 2.5 × 2.5 mm | extended, C1518762 |
| U3, U4 | TI DRV8210DRLR | H-bridge | SOT-563 | extended, C3681297 |
| U5 | Sensirion SHT45-AD1F-R2 | temperature and humidity, its membrane | DFN-4, 1.5 × 1.5 mm | extended, C5360602 |
| U6 | TI OPT3001DNPR | light, n.f. | USON-6, 2 × 2 mm | extended, C90462 |
| Q1 | HONGJIACHENG HL2305 | P-channel, the guard | SOT-23 | preferred, C28646261 |
| Q2, Q3 | Hongjiacheng HL3401A | P-channel | SOT-23 | preferred, C7420349 |
| Q4 | AOS AO3400A | N-channel | SOT-23 | basic, C20917 |
| Q5 | AOS AO3400A | N-channel, n.f. | SOT-23 | basic, C20917 |
| D1 | MDD M7 | 1 A, 1000 V | SMA | basic, C95872 |
| D2 | Hongjiacheng SMF5.0A | TVS, 5 V | SOD-123FL | preferred, C19077497 |
| D3 | Hongjiacheng H5VUT2U | ESD, two lines | SOT-23 | preferred, C20615824 |
| L1 | Murata DFE201612E-2R2M=P2 | 2.2 µH, 2.4 A | 2.0 × 1.6 mm | extended, C337893 |
| K1 | TE PE014F02 | bistable relay, 2.2 V coil | THT, 20 × 10 mm | extended, C22417770 |
| J1 | Kefa KF301-5.0-2P | screw terminals, 2 poles, 5 mm | THT | extended, C474881 |
| J2 | HRO TYPE-C-31-M-12 | USB-C, 16 pins | SMD | extended, C165948 |
| J3 | Kyocera 046824610000846+ | FPC, 10 contacts, 0.4 mm | SMD, right angle | extended, C6961811 |
| J4 | JST SM02B-SRSS-TB | 2 pins, 1.0 mm, n.f. | SMD, right angle | extended, C160402 |
| J5 | Tag-Connect TC2030-NL | pads alone | — | — |
| J6 | the DCF77 receiver's pads | n.f. | — | — |
| BT1 | Keystone 5223 | the cells' plus, a button with a tab | THT, 11.2 × 12.0 mm, 18.3 mm with the tab | extended, C238137 |
| BT2 | Keystone 5201 | the cells' minus, a spring with a tab | THT, 11.2 × 12.0 mm, 18.3 mm with the tab | extended, C238135 |
| BT3 | Keystone 5210 or 5211 | the cells' bridge, a spring and a button with a tab, left or right | THT, 24.6 × 11.9 mm, 18.5 mm with the tab | extended, C5906000 or C6694057 |
| LS1 | Same Sky CPT-1495CI-300 | passive piezo | THT, Ø14 mm | by hand |
| SW1–SW7 | XKB TS-1187A-B-A-B | 1.6 N | SMD, 5.1 × 5.1 mm | basic, C318884 |
| SW8 | Omron D2F-01L | hinge lever, SPDT | THT | extended, C231335 |
| R8, R9 | UNI-ROYAL 0402WGF1003TCE | 100 kΩ, 1 % | 0402 | basic, C25741 |
| R12 | UNI-ROYAL 0402WGF1003TCE | 100 kΩ, 1 %, n.f. | 0402 | basic, C25741 |
| R2 | UNI-ROYAL 0402WGF3302TCE | 33 kΩ, 1 % | 0402 | basic, C25779 |
| R3 | UNI-ROYAL 0402WGF3301TCE | 3.3 kΩ, 1 % | 0402 | basic, C25890 |
| R4 | UNI-ROYAL 0402WGF5100TCE | 510 Ω, 1 % | 0402 | basic, C25123 |
| R5, R6 | UNI-ROYAL 0402WGF5101TCE | 5.1 kΩ, 1 % | 0402 | basic, C25905 |
| R7 | UNI-ROYAL 0603WAF1504T5E | 1.5 MΩ, 1 % | 0603 | preferred, C4172 |
| R1, R10, R11, R17, R18 | UNI-ROYAL 0402WGF1002TCE | 10 kΩ, 1 % | 0402 | basic, C25744 |
| R13, R14 | the light's resistance | to the light, n.f. | 0402 | — |
| R15 | UNI-ROYAL 0402WGF4700TCE | 470 Ω, 1 % | 0402 | basic, C25117 |
| R16 | UNI-ROYAL 0402WGF3300TCE | 330 Ω, 1 % | 0402 | basic, C25104 |
| R19 | UNI-ROYAL 0603WAF220KT5E | 2.2 Ω, 1 % | 0603 | basic, C22939 |
| C1, C2, C6, C7 | Samsung CL31A226KAHNNNE | 22 µF, X5R, 25 V | 1206 | basic, C12891 |
| C4, C5 | Samsung CL31A107MQHNNNE | 100 µF, X5R, 6.3 V | 1206 | basic, C15008 |
| C3, C8–C10, C12 | Samsung CL05B104KB54PNC | 100 nF, X7R, 50 V | 0402 | basic, C307331 |
| C11 | Samsung CL05B104KB54PNC | 100 nF, X7R, 50 V, n.f. | 0402 | basic, C307331 |
| C13 | Samsung CL05B103KB5NNNC | 10 nF, X7R, 50 V | 0402 | basic, C15195 |
| C14 | Samsung CL10A475KO8NNNC | 4.7 µF, X5R, 16 V | 0603 | basic, C19666 |

## The footprints

For drawing the board in EasyEDA: each part's land, whether LCSC's own footprint for its code
serves, and what to hold it against before it is placed. A footprint taken from the library is
held against its maker's sheet all the same: the pads, pin 1 and the orientation.

| ref | the land | LCSC's footprint | hold against |
|---|---|---|---|
| U1 | the BM20E's pads on Fanstel's grid of 0.9 mm, columns A–K without I, rows 1–9 (Fanstel's BM20C Product Specifications v1.00, the drawings) | none: drawn from Fanstel's drawing | A1's corner; the pads named in *U1*; if the BM20C is to be tried on the same land, its antenna's end at the board's edge, kept clear of copper ([`PARTS.md`](PARTS.md)) |
| U2 | WSON-10 (DSK), 0.5 mm pitch, the thermal pad (SLVSET3D, the package outline) | C1518762 | the pins in *The supply*; C1, C2 and L1 as TI's layout (10.1, 10.2) |
| U3, U4 | SOT-563 (DRL) (SLVSFY8B, the package outline) | C3681297 | pin 1's corner; the pins in *K1* |
| U5 | DFN-4, 1.5 × 1.5 mm, without the die pad's land (SHT4x V7.3, 5.3, figure 17) | C5360602 | pin 1 by the laser's dot (5.4); no copper under the die pad |
| U6 | USON-6 (DNP), its thermal pad (SBOS681C, 12.2 and 10.2) | C90462 | pin 1; its view to the room, nothing tall beside it (10.1) |
| Q1–Q5 | SOT-23: 1 gate, 2 source, 3 drain (Hongjiacheng's HL2305 and HL3401A, Rev 2.0; AOS's AO3400A, its drawing, the gate beside the dot) | each one's code | pin 1 |
| K1 | five holes of Ø 1.3 mm on a grid of 2.5–2.54 mm, seen from below (TE, S0176-BA) | C22417770 | A1, A2, 11, 12 and 14 as S0176-BB; the slot between the coil's pins and the contact's |
| J1 | two holes of Ø 1.2 mm at 5.0 mm (Cixi Kefa, KF301-5.0, revision A) | C474881 | on the 230 V side, its screws reachable |
| J2 | USB-C of 16 pins, its shell's legs through the board, HRO's recommended layout | C165948 | the pins by their names in *J2* |
| J3 | pads 0.25 × 0.6 mm at 0.4 mm over 3.6 mm, two holding pads at 4.85 mm outside (Kyocera's 6824 drawing, *Mounting layout*, A 3.6 for 10) | C6961811 | the display's contact 1 on J3's pin 1: the connector's contacts above and below take the FPC either face up, so the board's side and the FPC's bend set which end is pin 1 |
| SW1–SW7 | SMD, four pads, 5.1 × 5.1 mm (XKB's drawing TS-1187A-X-X-X, A0) | C318884 | which pads are joined inside, by the drawing |
| SW8 | through-hole, 12.8 × 5.8 mm | C231335 | COM, NC and NO by Omron's drawing |
| BT1–BT3 | a plated slot for each plate's tab, 3.0 mm wide, the plate 0.51 mm thick; BT1 and BT2 with their centres 14.0 mm apart, BT3 56.9 mm from them, plate to plate (K75, pp. 18 and 42) | each one's code | the tab's place on each plate by p. 18's drawings; the 5210 or the 5211 by the side its tab is on |
| J5 | TC2030-NL's land, by Tag-Connect's drawing | — | pin 1; the keep-out round it |
