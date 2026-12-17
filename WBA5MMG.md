<div align="center">

# The WBA5MMG

**The second version: ST's STM32WBA5MMG, its pads, its pins and its sleep.**

↑ [NIC-Agni](README.md)

</div>

---

The unit is described on the WB5MMG in [`PRINCIPLE.md`](PRINCIPLE.md); this page holds what
differs on ST's STM32WBA5MMG, the module of the second version. The rest of the board stays: the
supply with the rail's capacitors, the display and its switch, the sensor, the relay and its
bridge, the buttons, the lid switch as a changeover, the piezo.

## The module

- **An STM32WBA55UG inside,** in UFBGA59, on a SiP-LGA76 of 8 × 12.5 mm; VDD 1.71–3.6 V (ST
  DS14801 Rev 4, table 2). SRAM1 and SRAM2 of 64 kB each (DS14127 Rev 10).
- **Both crystals are inside,** 32 MHz and 32.768 kHz. The 32 MHz crystal's trim is taken from
  the OTP at 0x0BF9000E into RCC_ECSCR1.HSETRIM; the firmware changes nothing else in RCC_ECSCR1
  (DS14801 3.2).
- **No VBAT pad** (table 1): the clock is kept through a change of cells by the rail's capacitors
  alone (below).
- **The antenna is inside,** at the module's top: pads 50 (ANT_OUT) and 51 (ANT_IN) joined on the
  board (figure 2), the keep-out of figure 4 around it. The module's edge with the antenna lies
  on the board's edge, not inside the board and not over it, best in the middle of that edge
  (ST AN6305 Rev 2, 5); no ground lies in the antenna's clearance (figure 36), whose size ST
  gives for its own boards in figure 19 and for a plastic box in figure 52, taken into the
  board's drawing; the box's plastic and any metal keep their distance (9).
- **Pads 2, 3, 4, 5, 56 and 59 stay unconnected,** pads 2 to 5 not to ground and not to each
  other; every other ground pad goes to ground (AN6305 Rev 2, 6).

## The pins

The module's pads (DS14801 Rev 4, table 1, figure 2) and the processor's functions (DS14127
Rev 10, tables 24 to 26); the outer ring alone, 32 lines:

| pad | pin | line | function |
|---|---|---|---|
| 7 | PA10 | the relay's bridge, IN1 | TIM3_CH1, AF2 |
| 8 | PA9 | the relay's bridge, IN2 | TIM3_CH2, AF2 |
| 9 | PB14 | the DCF77 receiver's T | input, wake line 14 |
| 10 | PB13 | the DCF77 receiver's PON | output |
| 11 | PB12 | the front light's MOSFET | TIM2_CH1, AF1 |
| 12 | PB11 | the front light, found by its resistance | input with its pull-down at a start, then analog |
| 14 | PA7 | the cells' divider, on | output |
| 15 | PA6 | the cells' divider, its middle | ADC4_IN3 |
| 16, 17 | PA4, PA3 | the alarm's piezo | TIM16_CH1 and TIM16_CH1N, AF14 |
| 24 | PA1 | the reset button | input, its pull-up, wake line 1; WKUP3 out of Standby |
| 25–30 | PA2, PB9, PA5, PC13, PB8, PB6 | buttons | inputs, wake lines 2, 9, 5, 13, 8, 6 |
| 31 | PB7 | the lid switch | input, wake line 7; WKUP5 out of Standby |
| 32 | PB3 | the display's RST | output |
| 33 | PB5 | the display's SCS | output |
| 34 | PA15 | the display's SI | SPI1_MOSI, AF5 |
| 35 | PB4 | the display's SCLK | SPI1_SCK, AF5 |
| 37, 38 | PA14, PA13 | programming, SWCLK and SWDIO | AF0 |
| 39 | PA12 | the display's supply, its MOSFET's gate | output |
| 40 | PA11 | the display's VCOM | LPTIM2_CH1, AF14 |
| 41 | PB2 | the sensors' I²C, SCL | I2C3_SCL, AF6 |
| 42 | PB1 | the sensors' I²C, SDA | I2C3_SDA, AF6 |
| 43 | PB0 | the sensors' supply and their I²C pull-ups | output |

- **Each side serves one part of the board:** the relay's bridge, the DCF77 receiver, the front
  light, the cells' divider and the piezo on the right, beside VDDA (20) and VDD (22); the reset
  button, the buttons, the lid switch and the display's SPI at the bottom; programming, the
  display's supply and VCOM and the sensors on the left; the antenna at the top.
- **Left free:** PA8 (13), PA0 (18) and PB15 (44).
- **Nine wake lines,** one per pin number as on the WB5MMG: the six buttons, the lid switch, the
  reset button and the DCF77 receiver.
- **PC13 is a button:** it disturbs the 32 kHz crystal on the chip's UFQFPN package alone, not in
  the module's UFBGA (ES0592 Rev 7, 2.2.10).

## The sleep

- **Asleep it is in Stop 1,** as VCOM's low-power timer runs in Stop 0 and 1 but not in Standby
  (DS14127 table 11), and the settings are in RAM. Stop 1 draws 6.5 µA typical at 3.3 V and
  25 °C through the processor's SMPS, SRAM1 kept and ULPMEN at 1, no maximum given (table 52),
  against Stop 2's 4.4 µA on the WB5MMG. With both SRAMs kept, as the radio's stacks may want, its
  figure is **to read**.
- **With the front off** the display is off and no VCOM is needed: the processor holds in
  Standby, the clock alone running on the 32 kHz crystal at its least drive, 450 nA, and ULPMEN
  at 1, woken by the lid switch on WKUP5 (PB7) and, with the cells in, by the reset button on
  WKUP3 (PA1). Standby with the clock draws 2.76 µA at 3.3 V with
  ULPMEN at 0 (table 54), of which the brown-out reset running whole takes 1.7 µA typical, 2.5 µA
  at most, where ULPMEN at 1 samples it every 12–30 ms (table 43): some 1.1 µA, worked out, not
  given. With the two MOSFETs off at 1 µA at most each, some 3.6 µA with a margin, the rail's
  72–90 µF hold it some 32–40 s down to 1.71 V. The settings are in the flash always and Z's copy
  is written there as the front comes off, as on every version; the wake out of Standby is a
  start that finds the clock running. ULPMEN at 1 wants VDD to fall no faster than 250 ms/V in
  Standby (table 42); the rail falls some 20 s/V.
- **ES0592 Rev 7, considered:** a reset at Standby's entry can leave the chip stuck until a
  power-on reset, with no workaround (2.2.22): the watchdog is refreshed just before the entry and
  frozen in Standby, so that none falls there; PA2 and PA7 may glitch where Standby holds them
  (2.2.20): the hold leaves them out, PA7 with the board's pull-down, PA2 an input; the instruction
  cache may fail after Stop (2.2.15, 2.2.27): it stays off.

## The port

The processor's side of `firmware/port/wba5mmg/`, held to ST's headers (stm32wbaxx-hal-driver
v1.11.0, cmsis-device-wba v1.11.0) by `make wba5mmg`; the whole program, with the radio's
stacks, linked by `make image-wba` from STM32CubeWBA v1.11.0 as `tools/st_wba.sh` fetches it.

- **32 MHz:** the crystal undivided, in range 1, on the step-down converter, as the radio needs
  it and as ST's Zigbee_TempMeas_Server_SED for the NUCLEO-WBA55CG runs (STM32CubeWBA v1.11.0),
  kept by ST's clock manager (`scm.c`); out of Stop the processor runs on the HSI16 until the
  crystal is back and has settled, some 200 µs timed on TIM17. ADC4 runs on the clock halved,
  16 MHz, and the I2C's and the SPI's timings are those of 16 MHz with their dividers doubled.
- **The cells' divider is sampled for 79.5 cycles,** 4.97 µs at 16 MHz: its 5 kΩ lie between the
  4.7 kΩ that wants 3.34 µs and the 6.8 kΩ that wants 4.75 µs at 12 bits (DS14127 Rev 10,
  table 84).
- **The port's interrupts below the radio's:** the clock's, the pins' and the tick at priority 6,
  the radio's at 0 and 5, ST's clock manager's at 1.
- **Standby,** with the front off or the cells spent, once the core has put the unit to sleep:
  woken by the lid switch's next change, WKUP5 on PB7, ST's second source for that line
  (stm32wbaxx_hal_pwr.h, PWR_WAKEUP_PIN5_HIGH_2); the outputs are held where they stood, each
  by its pin's pull-up or pull-down and not driven (ST RM0493 Rev 7, 11.7.8, table 93), which
  holds as every held line is off and ends in a gate or an input, and are let go at the start
  once the pins are set again; no RAM kept. A start with the front off goes back to Standby
  at once, the core not woken, so that a change of cells takes from the rail's capacitors no more
  than a start; with the cells spent, the front coming off is therefore not in the log.
- **The reset button with the front off** wakes Standby on WKUP3, PA1's own wake line and its
  first source, at the low level (stm32wbaxx_hal_pwr.h, PWR_WAKEUP_PIN3_LOW_1; DS14127 Rev 10,
  table 24). The start counts the 5 s of the hold itself, the core not started; held that long,
  the factory reset is done in the flash and the unit goes back to Standby, the radio not
  started, so that the network's keys are erased and the gateway is not told. Standby's hold
  takes PA1 with its pull-up: each pin's state in Standby can be kept with its pull-up, its
  pull-down or floating (DS14127 Rev 10, 3.12, Low-power modes), by the retention of the pins'
  state that ST's HAL sets (`HAL_PWREx_EnableStandbyIORetention`): an input with its pull-up
  keeps the pull-up (RM0493 Rev 7, 11.7.8, table 93).
- **The watchdog frozen in Standby** by its option's bit, IWDG_STDBY, cleared at the first start
  and loaded by a reset, as ST's HAL writes the options.
- **The flash** is written by 16 B, the least it writes, and erased by pages of 8 kB: each of the
  core's pages of 4 kB is the first half of one, 104 kB at the flash's end. The core's records are
  multiples of 16 B on every version. Each write and each erase waits for a window the radio
  leaves free, asked of the link layer's scheduler as ST's Flash Manager asks it
  (`flash_manager.h`: 4 ms for an erase, 1 ms for a write, 100 µs to spare); a window not given in
  0.5 s, the work goes on without it. A word that a cut write left unreadable raises the NMI
  when it is read (RM0493 Rev 7, 7.9.10): the firmware clears it and reads on, the record
  failing its check.
- **The clock is not calibrated:** the module's crystal's accuracy is not given (DS14801 Rev 4).

## The radio

`firmware/port/wba5mmg/radio.c`, ST's STM32_WPAN run in the processor, as the WB5MMG's radio
does the same work through its second core.

- **ST's stacks and their setting:** the libraries and the defines of ST's BLE_HeartRate_Zigbee
  for the NUCLEO-WBA65RI (STM32CubeWBA v1.11.0), ST's one example of Bluetooth and Zigbee
  together, with Zigbee's library of an end device (`ZigBeeProR23_RFD.a`); ST's sequencer run
  from the core's loop, and the unit asleep only when no task of the stacks waits.
- **Bluetooth** serves the phone's window as on the WB5MMG: one link, the service with its two
  characteristics, the name Agni, the address from the module's unique number. No pairing:
  the public-key accelerator, which only Secure Connections' pairing uses, is left out.
- **Zigbee** is a sleepy end device with the thermostat's clusters, as on the WB5MMG; its parent
  polled every 7.5 s, its state kept in the core's pages of the network. The stacks keep nothing
  else in the flash.
- **Stop 1** with the radio in its own sleep, as ST's Zigbee_TempMeas_Server_SED sleeps.
- **The size:** some 497 kB of the 920 kB of flash below the core's pages; 68 kB of RAM taken,
  59 kB left to the stacks' heap (ST's SED example gives it 32 kB) and 4 kB to the stack.
- **No Thread with Matter:** ST's Matter, X-CUBE-MATTER, is for the STM32WBA6 alone (WBA63, WBA64
  and WBA65, 2 MB of flash and 512 kB of RAM), the WBA5 serving it only as Thread's radio
  co-processor beside another processor (ST, X-CUBE-MATTER data brief Rev 4, as ST's pages give
  it; the brief itself not read); and Nordic's Matter thermostat takes 162 kB of RAM on the
  nRF54LM20 ([`BM20E.md`](BM20E.md)), more than the WBA5's 128 kB. Thread without Matter carries no
  thermostat. The WBA5MMG carries Bluetooth and Zigbee. ST's flyer for the series (FL2505STM32WBA,
  May 2025) gives the same: Matter on the WBA63, WBA64 and WBA65, Zigbee and Thread alone on the
  WBA54, WBA55 and the module.
- **ST's module with the STM32WBA6** is the STM32WBA6M, STM32WBA6MOIH6, the only module with the
  WBA6 found (searched: Fanstel, Minew, Ezurio, Murata, u-blox, Würth, Ebyte, Quectel,
  Wireless-Tag, Seeed, RAK, Insight SiP, Holyiot, Feasycom, Skylab, Jinou). It carries 2 MB of
  flash and 448 + 64 kB of RAM (Arm Keil's device page), enough for Matter; ST's board for it is
  the B-WBA6M-WPAN. LGA141 of 11.1 × 13.4 mm as a search quotes ST's product line overview, not
  read: another footprint than the WBA5MMG's LGA76 of 8 × 12.5 mm. Its antenna, crystals,
  certification, die and sleep are not known: its datasheet is not in hand, and DS14736 Rev 4
  covers the chips alone. Whether X-CUBE-MATTER runs on it is not known; ST's Matter platform
  certified on Thread is the STM32WBA65I-DK1 kit, and of X-CUBE-MATTER's device types the
  dimmable light alone is ready for certification (ST's community post and wiki, as a search
  gives them).
- **No version with the STM32WBA6M for now:** it has no datasheet or certification out, and of
  the shops searched through Findchips one alone lists it, some $4.5 each in reels of
  1 400; Thread with Matter is the BM20E's.

## Open

- Stop 1's current with both SRAMs kept, and its maximum.
- Bluetooth and Zigbee together on the WBA5: ST's one example is for the WBA65.
- From where the link layer's scheduler opens the flash's window; taken to be its interrupt, the
  wait bounded at 0.5 s.
- The sleep clock's accuracy, given to the stack as the worst, 500 ppm.
- The die revision the modules carry, and which of ES0592's errata it brings.
- The clock's accuracy, for its calibration.
