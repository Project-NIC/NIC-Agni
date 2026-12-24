<div align="center">

# The BM20E

**The module: Fanstel's BM20E, its pads, its pins, its sleep, its port and its radio.**

↑ [NIC-Agni](README.md)

</div>

---

The unit is described in [`PRINCIPLE.md`](PRINCIPLE.md); this page holds its module, Fanstel's
BM20E with Nordic's nRF54LM20A: its pads and pins, its sleep, the firmware's port to it and its
radio. Nordic's sheet is the nRF54LM20A/B Datasheet v1.0 (4539_001), its sections given alone
below; Fanstel's is the BM20C Product Specifications v1.00, which covers the BM20E.

## The module

- **An nRF54LM20A inside,** in its CSP98 package (PAAA, 10.1.4), on a module of 10 × 15 mm with a
  u.FL connector for an external antenna (Fanstel pp. 1, 4, 7); VDD 1.7–3.6 V (Fanstel's pin
  table). 2036 KB of RRAM and 512 KB of RAM (the sheet's first page).
- **Both crystals are inside,** 32 MHz and 32.768 kHz (Fanstel's first page); the 32 kHz crystal's
  accuracy is not given.
- **No VBAT pad:** the clock is kept through a change of cells by the rail's capacitors alone
  (below).
- **The pads** are a grid of ten columns, A to K, by nine rows, 0.9 mm apart, of 0.4 mm; row 9 is
  cut at the module's bottom edge, and row 1's pads are ground (Fanstel p. 7, pp. 10–12).
- **The antenna is on a short cable inside the case,** where no metal is near it: the cells, the
  display and the relay away from it. The u.FL connector is on the module's top, 2.4 mm from its
  right edge and some 2 mm below its top edge, in the 6 mm above row 1 (Fanstel p. 7); Fanstel
  sets no condition on mounting the BM20E, while a module with its antenna on board wants that
  antenna off the board or over no copper and all metal 30 mm from it (p. 17), which a small case
  with two AA cells does not give.
- **The series by its antenna,** the same chip on the same pads (Fanstel's first page, p. 20):
  the BM20M's antenna drawn on its board +6.65 dBm radiated and 110 m between two modules at
  1 Mbps; the BM20C's chip antenna +12.6 dBm and 189 m; the BM20E with Fanstel's dipole ANT000
  +14.37 dBm and some 686 m, estimated from 490 m at 2 Mbps. Which antennas the BM20E's
  certifications cover, ANT000's gain and the cable's loss: not read, to ask Fanstel.
- **The board takes the BM20C too,** on the same pads, its chip antenna's 5.5 mm at the board's
  top edge and kept free of copper (p. 17), so that the first boards are fitted with either and
  compared.

## The pins

The module's pads (Fanstel pp. 10–12) and the processor's functions (3.3; 8.9.3; 10.1.4,
table 81), checked by a script against both tables; the two outer rings alone, 27 lines:

| pad | pin | line | function |
|---|---|---|---|
| K2, J2 | P3.10, P3.12 | the relay's bridge, IN1 and IN2 | PWM20, channels 0 and 1 |
| K4 | P1.12 | the DCF77 receiver's T | input by its sense, GPIOTE20 |
| J4 | P1.10 | the DCF77 receiver's PON | output |
| K5 | P3.00 | the front light's MOSFET | PWM21, channel 0 |
| J5 | P1.30 | the front light, found by its resistance | input with its pull-down at a start, then disconnected |
| K7 | P3.09 | the cells' divider, on | output |
| J7 | P1.00 | the cells' divider, its middle | SAADC, AIN0 |
| K8, J8 | P1.06, P1.27 | the piezo's bridge, its two inputs | PWM22, channels 0 and 1 |
| K3, J3 | SWDCLK, SWDIO | programming, on Tag-Connect's pads with G2, the reset | — |
| H7, G6, G7 | VBUS, USB's two data lines | the USB connector: its 5 V, ahead of D1, through 2.2 Ω with 4.7 µF to ground, and D+ and D− straight | USBHS |
| G9, H9, J9, K9, G8 | P1.19, P1.09, P1.26, P1.31, P1.08 | the five buttons of the front | inputs, their pull-ups, GPIOTE20 |
| D8 | P3.06 | the display's VCOM | GPIOTE20's task, from GRTC by DPPI |
| E8 | P1.25 | the display's SCS | output |
| F8 | P1.17 | the display's SCLK | SPIM20's SCK, a clock pin |
| D9 | P0.05 | the display's supply, its MOSFET's gate | output |
| E9 | P1.16 | the display's SI | SPIM20's SDO |
| F9 | P1.18 | the display's RST | output |
| C9 | P3.07 | the sensors' I²C, SDA | TWIM21's SDA |
| A3 | P0.06 | the lid switch | input by its sense, GPIOTE30; wakes System OFF |
| A5 | P0.00 | the function button | input, its pull-up, GPIOTE30 |
| A6 | P0.02 | the reset button | input, its pull-up, GPIOTE30; wakes System OFF with the front off |
| A7 | P3.03 | the sensors' I²C, SCL | TWIM21's SCL, a clock pin |
| A8 | P1.02 | the sensors' supply and their I²C pull-ups | output, NFC's second pad as a pin |

- **Each side serves one part of the board:** the relay's bridge, the DCF77 receiver, the front
  light, the cells' divider and the piezo's bridge on the right, each pair side by side, beside the
  programming pads; the display at the bottom left, its six lines one block of two by three
  (D8–F8, D9–F9), and the five buttons of the front beside it; the sensors, the lid switch, the
  function button and the reset button on the left; the antenna's connector at the top.
- **The buses' lines side by side,** where the module allows it: SCLK and SI on neighbouring balls
  (F8, E9), as a data line wants to be close to its clock pin (10.1.2, table 79). The sensors' bus
  is split around the corner, SCL at A7 and SDA at C9 with the ground pads A9 and B9 between them:
  P3.03 is the left side's one clock pin on P1 or P3, and P3.07 the nearest P3 to its ball (H4,
  G5). The module forces it.
- **Only P0, P1 and P3:** P2 can neither wake the processor nor sense a level nor use GPIOTE, and a
  peripheral's pins share one port (8.9.3, table 41). GPIOTE20 serves P1 and P3, GPIOTE30 P0, the
  peripheral and the low-power domains (3.3).
- **NFC's two pads as pins** (8.13.3): P1.02 is the sensors' supply; P1.01, on the inner pad C4,
  is not brought out and is driven to P1.02's level, as the two pads leak into each other when
  their levels differ, by an amount not given.
- **The processor's pulls** are of 12–16 kΩ up and 12–18 kΩ down (11.7.1): a button held draws
  some 0.25 mA.
- **Left free:** B2–B6 (P2.01, P2.00, P2.03, P2.04, P2.05), J6 and K6 (P2.09, P2.08), A4 with no
  pin, and row 2's middle, C2, D2, E2, F2 and H2 (P0.04, P0.01, P2.02, P1.15, P3.05), whose tracks
  would run toward the top, where the BM20C's antenna lies. G2 is the reset pin; H7, G6 and G7 are
  USB's (above).

## The sleep

- **Asleep it is in System ON,** Zephyr's idle, the kernel's timer on GRTC and all the RAM kept:
  4.3 µA typical with GRTC on the 32 kHz crystal and 512 KB kept, 1.1 µA with 32 KB kept and no
  GRTC, no maximum given (11.2.1.1). VCOM runs from GRTC by
  DPPI with no processor (below); what GRTC's waking twice a second for it costs is not given.
- **With the front off** the display is off and no VCOM is needed: the processor is in System OFF,
  the SYSCOUNTER alone running on the 32 kHz crystal, 1.0 µA typical, 0.7 µA without it (11.2.1.1),
  woken by the lid switch's pin sensing the level it has not and, with the cells in, by the reset
  button's pin sensing a press on its pull-up, and by the USB cable's VBUS (5.2), the USB regulator
  left started (below). Zephyr's call for a wake by GRTC, which keeps one channel of the
  SYSCOUNTER's armed and stops the rest, needs a time: 30 days, after which the unit starts, finds
  the front still off and sleeps again. Zephyr's System OFF lets go of all the RAM's retention and
  clears RESETREAS before it enters (`soc/nordic/common/poweroff.c`;
  `drivers/timer/nrf_grtc_timer.c`). With the two MOSFETs off at 1 µA at most each, some 3 µA, the
  rail's 72–90 µF hold it some 38–48 s down to 1.7 V at the typical figure; no maximum is given. The
  wake out of System OFF is a start that finds the clock running.
- **The pins keep their levels** through System OFF and through its wake (5.8.10, table 22): no
  hold is set and none let go. The watchdog stops in System OFF (8.29.2).
- **The reset button with the front off:** its wake is a start that counts the 5 s of the hold
  itself, the core and the stacks not started; held that long, the factory reset is done in the
  RRAM and the unit goes back to System OFF. The network is not told then: what the stack keeps
  is left at the next start with the front on (below).
- **The USB cable with the front off:** its wake is a start in which MCUboot waits its 3 s for a
  program; the program then waits for the USB stack's word of the cable, 200 ms at most, not a
  sheet's figure, and with the cable in it starts the core and the stacks and stays in System ON:
  the core's state is that of the front off, its relay reset and its display off, no readings, the
  cable's window and the reset button served, the hold's factory reset made by the core. With the
  cable out the unit goes back to System OFF.

## The port

`firmware/port/bm20e/`, on Zephyr in the nRF Connect SDK v3.4.2, with nrfx 4.3.2 (hal_nordic
2a63cca), built by west for the nRF54LM20 DK's board files, `nrf54lm20dk/nrf54lm20a/cpuapp`, with
the folder's overlays and configurations, together with the radio (below).

- **Zephyr's and nrfx's parts:** the kernel runs the main loop, its nap on a semaphore and the
  alarm on a kernel timer; Zephyr's drivers run the PWMs, the RRAM and the watchdog (WDT31, 32 s);
  the pins, TWIM21, SPIM20 and the reset's registers are the port's through nrfx's HAL, the buttons'
  and the lid's lines through nrfx's GPIOTE by their sense, with no channel and no fast clock, and
  the cells through nrfx's SAADC driver. Zephyr's GPIO driver is left out, and with it the DK's
  console, as UART20 is SPIM20's instance, and the DK's buttons and LEDs, which the Zigbee add-on's
  helpers would take.
- **The clock** is GRTC's SYSCOUNTER of 1 µs, which runs on through System OFF and a soft reset and
  is cleared by every other reset (8.11; table 22). At each setting a record of the base, UTC and
  the SYSCOUNTER, goes to a ring of 256 records of 16 B in the RRAM, the port's own, and a mark to
  GPREGRET[1], which only a power-on, a brown-out or a glitch clears. At a start the clock is kept
  where the mark is there, a record is whole, and RESETREAS shows a wake from System OFF, the USB
  cable's too, or a soft reset alone (5.8.11.1). A reset by the watchdog or the reset pin loses it;
  the core then asks for the time as after a change of cells. Zephyr's reboot would stop and clear
  the SYSCOUNTER before a soft reset; `agni.conf` keeps it running
  (`NRF_GRTC_TIMER_STOP_AT_UNINIT`, `NRF_GRTC_TIMER_CLEAR_AT_UNINIT`). Before `main`, only a reset
  by the pin clears RESETREAS's other bits (the MDK's `system_nrf54l.c`); ZBOSS reads and clears it
  when it starts, after the port has read it.
- **The boot log** (`core/boot.c`, with NIC-SDK's `bootlog/`): the port reads RESETREAS first and
  the record keeps it as it stands; the phone names its bits as the MDK's `nrf54lm20a_types.h` has
  them, bit 0 first: `resetpin`, `dog0`, `dog1`, `ctrlapsoft`, `ctrlaphard`, `ctrlappin`, `sreq`,
  `lockup`, `off`, `lpcomp`, `dif`, `grtc`, `nfc`, `sectamper`, `vbus`. The steps are the port's
  `clock`, `usb`, `parts` and `radio`, then the core's `settings`, `sensor`, `cells` and `display`;
  the unit's own byte 0, `program`, is `zigbee` 1 or `thread` 2; a fatal reason is Zephyr's word
  (`cpu_exception`, `spurious_irq`, `stack_chk_fail`, `kernel_oops`, `kernel_panic`). The
  temperature is the die's, by MPSL's `mpsl_temperature_get` at MPSL's own priority
  (`mpsl_work_submit`). The RAM's last 1 kB before 0x2007FC00 is no image's (`rram.dtsi`): it keeps
  the run's record as it stands, the step it is in and its length through a soft reset and a lockup,
  which keep the RAM, and loses them at every other reset (table 22). A fatal error writes its
  reason and address there and restarts the unit softly, by the port's `k_sys_fatal_error_handler`
  in Zephyr's place, and the next start closes the run as `fault`. A start after the watchdog closes
  the run before as `watchdog`, after a lockup as `fault`, after the pin, a soft reset, the debugger
  or a tamper as `restart`; a run goes to System OFF closed by the switch or the cells, and one cut
  by a power loss keeps its end unknown.
- **The alarm** is a kernel timer at most an hour ahead, looked at again when it falls and set
  anew when the clock is set.
- **The cells:** the SAADC on its internal 0.9 V reference at gain 2/5, 2.25 V full scale for the
  divider's 1.8 V at most, ±1.2 % of gain error (11.18.1), so that a reading ends at 4.5 V, short
  of USB's line at its most; 14 bits, 256 samples in a burst, each acquired for 3 µs, what a source
  of up to 10 kΩ needs (8.18.8, table 56; 11.18.1 gives 0.5 µs), the divider giving 5 kΩ. The
  input's 735 kΩ (11.18.1, a typical figure) loads the divider's lower 10 kΩ: the cells are 2.0136
  times the input. Its offset is calibrated each time it starts.
- **The relay:** PWM20 at 32 kHz, one input held at 100 %, the other's duty worked out again after
  each sample of the cells, and the pulse cut by the program below 1.8 V at the next sample. A
  whole pulse lasts 20 to 21 ms, as TE wants 20 ms at the least (PE bistable, Rev. 0717).
- **The display:** SPIM20 at 1 MHz, its core clock of 16 MHz divided by 16 (3.3; 8.19.8.23), SCS,
  RST and the supply by pins. VCOM is GRTC's CC[0], the one channel that repeats by itself
  (8.11.2), toggling the pin through a GPIOTE20 task over DPPI, all in the peripheral domain, its
  interrupt left off. Zephyr gives CC[0] to the one asking for a channel that repeats, and its
  other users take the highest free channel first (`nrfx_grtc.c`); nothing else in the build asks
  for that one. Where Zephyr cannot give it, a kernel timer toggles the pin and wakes the processor
  twice a second.
- **The sensors:** TWIM21 at 100 kHz, its pins inputs while it runs as it wants them (8.24,
  table 67), held low while the sensors are off; the bytes it sends copied to RAM first, as
  EasyDMA reads no other memory.
- **The RRAM:** written by words of 128 bits and needing no erase; the core's erase of a page of
  4 kB writes 0xFF over each word not already so. A word takes at least 10 000 writes (11.17.1),
  and each round of a page costs its words two, the write and its erase: 5 000 rounds. So the
  settings take some 170 000 changes, 23 years at 20 a day; Z's copy some 13 years even if Z
  changes every day; the clock's ring some 1.3 million settings. Zephyr's driver commits the RRAM's
  write-buffer at the end of each write (COMMITWRITEBUF, `soc_flash_nrf_rram.c`), before the
  processor can sleep. The unit's area is 48 kB at 0x1E6000, below the Zigbee add-on's partitions
  (below): the core's 44 kB, then the clock's ring.
- **Random bytes** from Zephyr's secure generator; **the loader** is MCUboot (below); the asking
  resets the relay, as an update broken off would leave the unit in the loader, and is then a soft
  reset, which keeps the clock, made 200 ms after the command, so that its answer gets out first. A
  program comes over the cable alone, never over Bluetooth
  ([`WHY.md`](WHY.md#the-link-to-the-phone)).
- **The USB cable** (`usb.c`), in both programs: Zephyr's device stack with one CDC ACM port, as
  the SDK's samples set it up (`samples/subsys/usb/cdc_acm`), enabled on the stack's message of
  VBUS and disabled on its removal, the driver's own wait for VBUS bounded at 200 ms. The firmware
  knows the cable by the USB regulator's events, VBUS detected and removed (datasheet v1.0,
  5.9.1.1); VBUS powers only USB's lines, never the processor (5.9.1; table 91, its note). A valid
  VBUS wakes the processor from System OFF, as a start (5.2); the regulator must be started to
  detect VBUS (5.9.1.1.1), and whether that holds in System OFF the sheet does not say, so the
  standby leaves it started. The core hears of the cable's removal half a second late: the polarity
  guard's gate falls through R1 with the 4.7 µF at VBUS ([`BOARD.md`](BOARD.md)), and until it has,
  the cells would read their guard's diode lower and could pass for bad. The phone's frames go on
  the port as SLIP sends them ([`FRAMES.md`](FRAMES.md#over-the-cable)). Its numbers, Nordic's
  0x1915 and 0x8523, and its names are MCUboot's, and its serial number is the processor's own from
  HWINFO in both, so that the browser knows the loader as the same device.
- **MCUboot's serial recovery** over the same USB (`sysbuild/mcuboot.conf`, its overlay and
  `sysbuild.cmake`): its own CDC ACM port, waiting 3 s for a program at each start, only with the
  cable in, as NIC-SDK's VBUS gate has it
  ([`NRF.md`](https://github.com/Project-NIC/NIC-SDK/blob/main/NRF.md)); the gate's patch for
  MCUboot, made against the nRF Connect SDK v3.4.0, applies to v3.4.2's `main.c` with offsets of
  3 lines. Either slot is written as the upload names it, image 1 the first and image 2 the second
  (`MCUBOOT_SERIAL_DIRECT_IMAGE_UPLOAD`), the slot erased whole at the first chunk; once a program
  begins to come MCUboot stays in its recovery until the page restarts it, feeding the watchdog,
  which runs on through the soft reset (`boot_serial.c`, `mcuboot_config.h`).

## The radio

`firmware/port/bm20e/`: two programs, each carrying one network's stack beside Bluetooth, both kept
in the RRAM and swapped by MCUboot at a change of network.

- **Two programs:** Nordic's Zigbee and Thread cannot be one program: the Zigbee add-on's radio
  glue (`subsys/osif/zb_nrf_transceiver.c`) and OpenThread's in the nRF Connect SDK
  (`modules/openthread/platform/radio_nrf5.c`) both define the 802.15.4 driver's callbacks
  (`nrf_802154_received_timestamp_raw`, `nrf_802154_transmitted_raw`). So Zigbee's program and
  Thread's with Matter are built from the same folder, Thread's with `FILE_SUFFIX=matter`: the one
  running in MCUboot's first slot, the other in its second. A network chosen in the menu or from
  the phone that the program running does not carry asks MCUboot to swap the two for good at the
  next start (`boot_request_upgrade`, Zephyr's `include/zephyr/dfu/mcuboot.h`) and restarts; the
  settings, the clock and the unit's area are shared and stay, and Z and T's store is emptied, as
  at any change of network. Thread is offered only where the other program is found in the
  second slot (`FITTED_THREAD`).
- **Leaving a network** is the stack's own reset: on Zigbee ZBOSS's local reset
  (`zb_bdb_reset_via_local_action`, `zboss_api_bdb.h`), which sends the leave and clears ZBOSS's
  data; on Thread Matter's factory reset (`Server::ScheduleFactoryReset`), which deletes the
  fabrics, tells them by its Leave event, erases Matter's settings and restarts. A network the
  settings no longer name is left the same way at a start, and the programs are swapped only once
  the one running tells that it keeps none. A gateway that removes the unit, on Zigbee by its
  leave and on Matter by removing the last fabric, is written to the events' log as the network
  left.
- **The partitions** (`rram.dtsi`), the same in MCUboot and both programs: MCUboot's 96 kB at 0,
  its serial recovery over USB in it, built to 79 kB; two slots of 896 kB at 0x18000 and
  0xF8000; 4 kB unused; Matter's factory data, 4 kB at 0x1D9000, and its settings, 48 kB at
  0x1DA000; the unit's area, 48 kB at 0x1E6000; the Zigbee add-on's storage of 8 kB, where
  Zephyr's settings keep the keys PSA stores for ZBOSS, ZBOSS's 32 kB and its product
  configuration's 4 kB, at the add-on's own places from 0x1F2000 to the RRAM's end at 2036 kB.
  Each program declares only its own data (`boards/`). MCUboot swaps by moving
  (`SB_CONFIG_MCUBOOT_MODE_SWAP_USING_MOVE`), so that the program swapped out stays whole in the
  second slot, where Nordic's layout overwrites it (`sysbuild_internal.conf`).
- **Bluetooth** serves the phone's window in both (`window.c`): one link, the service with its two
  characteristics, the name Agni, no pairing; the page's link is the one that writes to the unit
  first, as Matter's own links come and go beside it. A link that writes nothing is let go as the
  window ends, and once a link is gone the unit advertises again while its window is open, so a
  phone that only connects keeps nobody out for longer than its window. While Thread's joining is
  under way with no fabric kept, such a link is left alone, as it may be Matter's own. Its events
  are queued for the main loop; two notifications at most are in flight, of the host's three
  buffers.
- **Zigbee's program** (`radio.c`): Bluetooth's host on Nordic's SoftDevice Controller and ZBOSS,
  the add-on's stack, sharing the radio through Nordic's MPSL, as the add-on's light switch runs
  them with its `overlay-multiprotocol_ble.conf` on the nRF54LM20 DK (its `sample.yaml`); its timer
  and its memory's sizes for an end device. The stacks run in threads of their own and Zephyr's idle
  sleeps when none has work, so the port asks for no window (`radio.h`). Zigbee is a sleepy end
  device with the thermostat's clusters ([`PRINCIPLE.md`](PRINCIPLE.md#the-network)); its parent
  polled every 7.5 s, its timeout 256 minutes. The weekly schedule's commands are taken by the
  endpoint's handler before ZBOSS's own table; a gateway's write is checked by the core in ZBOSS's
  thread, which takes the core from the main loop while it naps; Identify's start, with its time,
  and its stop go to the core by ZBOSS's notification (`ZB_AF_SET_IDENTIFY_NOTIFICATION_HANDLER`).
  ZBOSS keeps its own data in its partitions, so the port's pages of the network are not used. A
  network kept and lost is looked for by the add-on's rejoin, then once an hour.
- **Thread's program with Matter** (`radio_matter.cpp`): Matter over a sleepy Thread device, an
  ICD with long idle times, commissioned over Bluetooth, as Nordic's Matter thermostat and
  temperature sensor run on this DK (`samples/matter`). Nordic's thermostat's endpoint, with the
  thermostat's user interface added, and a humidity sensor on endpoint 2, as Nordic's weather
  station has its sensors (`applications/matter_weather_station`). The core's items are Matter's
  attributes as they are the ZCL's on Zigbee: the room's temperature LocalTemperature, the set
  temperature the occupied heating or cooling setpoint, the lowest and the highest the heating
  setpoint's limits, the output SystemMode (Heat, Cool, Off), the heating ThermostatRunningState,
  the function button's raise and the gateway's hold TemperatureSetpointHold and its duration
  TemperatureSetpointHoldDuration (the SDK's `thermostat-cluster.xml`), the units and the rights
  the user interface's display mode and keypad lockout, the humidity MeasuredValue. A gateway's
  write is checked by the core in Matter's thread, which takes the core from the main loop while it
  naps, and is set back where the core refuses it. The gateway's time and time zone go to the core's
  one clock, as Zigbee's Time cluster does: Time Synchronization's SetUTCTime taken by seconds,
  SetTimeZone by whole hours, its first entry, the one in force; summer time stays the core's, by
  the EU's rule, and Matter's DST offsets are not read. T is not filled over Matter (Open). Identify
  is the Matter SDK's cluster (`IdentifyCluster`) on both endpoints, of the type Display and without
  trigger effects: its time goes to the core, which blinks the display, as on Zigbee. Commissioning
  is opened by the menu's joining, which shows the setup code: its QR code and its eleven digits,
  made from the factory data by the Matter SDK's `GetQRCode` and `GetManualPairingCode`
  (`OnboardingCodesUtil.h`), as Nest's fourth Learning Thermostat shows its own on its display.
  Matter's own advertising and the window's share Bluetooth through Matter's arbiter, as Nordic's
  DFU over SMP adds its own. On or Off goes to the devices bound to the thermostat's endpoint
  whenever the output switches, as on Zigbee, by the Matter SDK's binding manager as Nordic's light
  switch sends its own: to a group without an answer, to a device sent once more over a new session
  after a timeout, as Nordic's does, each time the output as it is then. No Matter update over the
  air: it would overwrite Zigbee's program in the second slot; sysbuild's own turned off as well
  (`SB_CONFIG_MATTER_OTA=n`). No test event triggers: Nordic's defaults register the update's.
- **The data model** (`agni.zap`): the root of Nordic's temperature sensor, a sleepy device with
  ICD Management, without the update over the air, and with the Time Synchronization of the Matter
  SDK's light switch, its time zone feature alone (FeatureMap 0x01: no NTP, no trusted time
  source); Nordic's thermostat's endpoint with its Binding and the On/Off client of Nordic's light
  switch, its On and Off alone, heating and cooling without auto (FeatureMap 0x03, no
  MinSetpointDeadBand), the lowest heating setpoint 5 °C as the core's lowest,
  no outdoor temperature, with the thermostat's user interface from the Matter SDK's thermostat
  example; the weather station's humidity sensor on endpoint 2. `agni.matter` and `zap-generated/`
  are made from it by the Matter SDK's `scripts/tools/zap/generate.py` with ZAP
  v2025.10.23-nightly, the version the SDK names (`scripts/setup/zap.version`): once with the
  SDK's `zcl.json` and `app-templates.json` for `zap-generated/`, once with its default templates
  for `agni.matter`. Its Time Synchronization is built with the client of a trusted time source,
  which wants Matter's read client: it is on, as in Nordic's thermostat and light switch.
- **The size,** as the linker gives it, the USB cable's code in: Zigbee's program 453 kB and
  101 kB of RAM, Thread's with Matter 749 kB and 200 kB of RAM, of a slot of 896 kB less MCUboot's
  header and trailer, 880 kB, and the RAM's 510 kB; MCUboot with its recovery over USB 79 kB of its
  96 kB. The RAM not used is powered down by Nordic's library (`ram_pwrdn`). Nordic gives its own
  Matter thermostat on this DK 590 kB and 162 kB of RAM in release
  (`doc/nrf/protocols/matter/getting_started/data/memory_usage.yaml`).
- **The build:** both programs from the workspace of `tools/ncs.sh`, NIC-SDK's patch for MCUboot
  applied to it, each with MCUboot, with the Zephyr SDK 1.0.1's GCC 14.3, as the add-on's ZBOSS
  comes compiled for GCC 14's LTO alone; no warning from the unit's own code. Zigbee's program under
  the names of Zephyr's gnuarmemb setting, which ZBOSS's library wants; Thread's under the
  compiler's own by Zephyr's cross-compile setting, which finds the compiler's picolibc: Matter
  wants C++'s full library, which this compiler carries on picolibc alone, with no newlib. The
  Matter SDK's library is built by GN, the version its pigweed names (2255), with the Matter SDK's
  Python packages. The two programs' MCUboots differ only in their C library, so either serves both.

## Open

- The nRF54LM20A's errata, and the revision the modules carry.
- The USB cable and MCUboot's recovery, built and not tried on a unit: the CDC ACM port's
  speed, the browser's permission carried from the program's port to the loader's within
  MCUboot's 3 s, and MCUboot's USB after the cable is pulled in the middle of its recovery.
- The USB regulator's own current, started with no cable, in System OFF: not given.
- The unit's own USB numbers: Nordic's, MCUboot's own, until it has its own, as MCUboot's Kconfig
  asks of a product.
- MCUboot leaving its USB recovery: a user's report on Nordic's forum, for this processor and this
  version of the SDK, has it hang there, waiting on GRTC's counter that `sys_clock_disable()` had
  stopped before the USB was shut down
  ([DevZone 129795](https://devzone.nordicsemi.com/f/nordic-q-a/129795/mcuboot-hangs-in-nrfy_grtc_sys_counter_get-during-usb-cdc-acm-shutdown-on-nrf54lm20a)),
  no answer of Nordic's seen. To be looked up in the sources at the next build: a restart while the
  unit heats with the cable in would leave the relay set, as the start that resets it would not
  come.
- A phone that connects and writes nothing while Thread's joining is under way: its link is left
  alone, and the page finds no unit until it goes or the joining ends.
- The 32 kHz crystal's accuracy, for the clock's calibration and the radio's sleep clock.
- The sleep currents' maxima: the sheet gives typical figures alone; and what the RAM powered down
  saves, between the figures for 512 KB and 32 KB kept (11.2.1.1).
- Bluetooth beside a sleepy end device: built as the add-on's light switch builds the two, not
  run.
- The radio's carrier for the cells' test under the radio's load (`radio_tone`): the add-on builds
  the 802.15.4 driver without its carrier functions (`NRF_802154_CARRIER_FUNCTIONS_ENABLED=0`).
- The 32 kHz clock through a soft reset: Zephyr's reboot lets go of its own hold on it first;
  whether MPSL's hold keeps the crystal running is not read.
- System OFF while ZBOSS writes its data: the main loop's standby does not wait for ZBOSS's thread.
- ZBOSS's thread's stack, the add-on's 3328 B, with the core's calls made in it.
- A gateway's undivided write of several attributes: the core checks each alone.
- ZBOSS's writes to its 32 kB, how often, for the RRAM's 10 000 writes a word.
- The leak between NFC's two pads, not given (8.13.3).
- A pin's input leakage, not given (Nordic's datasheet v1.0): the 1.5 MΩ at the gate of the
  display's switch hold it off against the gate's 100 nA alone.
- Fanstel's idle current of the BM20E, 6.39 and 6.94 µA on two pieces, its state not given
  (BM20C Product Specifications v1.00, *Power Consumption*), against Nordic's 4.3 µA asleep that
  the sums take ([`PRINCIPLE.md`](PRINCIPLE.md#the-supply)).
- The SAADC's input resistance, 735 kΩ typical, with no spread given.
- A board of the unit's own in place of the DK's board files.
- "Close to the clock pin" (10.1.2), read as a neighbouring ball.
- MCUboot's swap there and back, and its time for 896 kB; it feeds the watchdog meanwhile, each
  channel of WDT30 and WDT31 (`mcuboot_config.h`).
- The clock through MCUboot's start and its swap.
- Thread's program, built, not run: Matter's settings of a sleepy device in `prj_matter.conf`,
  the data model, the arbiter's cancelling, which Nordic's samples do not use.
- Matter's test event triggers, which certification's tests use, are off with the update.
- MCUboot's signing key: both builds use MCUboot's own key for debugging.
- Matter's certification: a product's own vendor and product numbers and its attestation
  certificates come with the CSA's membership and certification; until then the unit carries the
  test ones of Nordic's thermostat and the test setup code, and which gateways take those is not
  read.
- On Thread: which gateways write a binding, not read; whether Matter's certification wants the
  setup code printed on the unit or its box as well as shown: not read.
- The network's sign in the bar on Thread: the display's signs are Zigbee's and Bluetooth's.
- The leaving, built, not run: whether ZBOSS's leave goes out before System OFF, and Matter's
  factory reset with Bluetooth's window open.
- A holiday over Matter, not carried, as on Zigbee
  ([`PRINCIPLE.md`](PRINCIPLE.md#the-settings)).
- T over Matter, not filled. Matter's thermostat has two schedules: the weekly one of Zigbee's
  form (ScheduleConfiguration), which the specification deprecates, and the newer one with
  presets (MatterScheduleConfiguration). Matter's SDK keeps neither: the weekly one's commands are
  a TODO and the newer one's list is empty, its write not implemented (`thermostat-server.cpp`).
  Matter thermostats on the market keep the schedule in the unit, set by their maker's own app,
  and Matter carries the setpoint and the mode: Eve Thermo by Eve's app, over Matter through Eve's
  own clusters (Google's case study of Eve); tado X by tado's app (tado's help); Nest by Google
  Home's app (reviews, not Google's own word). Google's Home APIs for Android apps read and write
  the newer schedules and presets (ThermostatTrait); no gateway is known to send a thermostat a
  schedule.
- Which gateways set the time and the time zone: Matter's own commissioner sets the time where
  Time Synchronization is present, and the zone and summer time where it is given them
  (`AutoCommissioner.cpp`); Apple's, Google's and Amazon's are not read.
