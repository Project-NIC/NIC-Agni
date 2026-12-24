# NIC-Agni's firmware

The firmware's skeleton: the core in plain C, which knows no module and no radio stack, and the
port of Fanstel's BM20E beneath it, with the computer's for the tests. The design it follows is in
[`PRINCIPLE.md`](../PRINCIPLE.md) and [`FRAMES.md`](../FRAMES.md).

| folder | what |
|---|---|
| `core/` | the thermostat's logic: the settings, the programs, the heating, the cells, the clock, the display and the buttons, the alarms, DCF77, the phone's frames, the events, the network as items, the boot log |
| `port/port.h` | what a module gives the core: the clock, the sensors, the cells, the relay, the buttons, the display, the light and the piezo, the flash by region, the radio |
| `port/host/` | the computer's port: a simulated unit for the tests |
| `port/bm20e/` | Fanstel BM20E, Nordic nRF54LM20A, on Zephyr in the nRF Connect SDK v3.4.2, Bluetooth and two programs swapped by MCUboot: Zigbee's on Nordic's Zigbee R23 add-on v2.0.0, Thread's with Matter on Nordic's Matter SDK. The processor's side in `port.c` on nrfx 4.3.2, the phone's window in `window.c`, the USB cable in `usb.c`, Zigbee's radio in `radio.c` with ZBOSS's memory in `zboss_mem.c`, Matter's in `radio_matter.cpp` with its data model `agni.zap`, `agni.matter` and `zap-generated/`; for west with `CMakeLists.txt` and `Kconfig`, `agni.conf` with `prj.conf` or `prj_matter.conf`, `sysbuild.conf` or `sysbuild_matter.conf`, `agni.dtsi` and `rram.dtsi` with each program's overlay in `boards/`, MCUboot's in `sysbuild/` with `sysbuild.cmake`, on the nRF54LM20 DK's board files; its pins, its sleep, its port and its radio in [`BM20E.md`](../BM20E.md) |
| `tests/` | the core's test on the computer; the settings' bytes held to `FRAMES.md`; with `SCREENS=<folder>` the screens it draws, as PBM pictures; `unit_host.c`, a simulated unit that the phone's page is tested against (`make test-page`, [`page/`](../page/README.md)) |
| `tools/ncs.sh` | fetches the BM20E's SDK and compiler: Nordic's Zigbee R23 add-on v2.0.0 with the nRF Connect SDK v3.4.2 as a west workspace, MCUboot, the Matter SDK with OpenThread, the Zephyr SDK 1.0.1's GCC 14.3 and GN, some 3 GB |
| `tools/font.py` | makes `core/font.c` and `font.h`: the letters from DejaVu Sans (Debian's `fonts-dejavu-core`), the symbols drawn |

- **The network is items:** the core speaks of the set temperature, the gateway's schedule and the
  reports; the port turns them into the ZCL's clusters on Zigbee or Matter's on Thread. One network
  at a time; Bluetooth beside it serves only the phone's window.
- **Z and T** are two programs sharing one store, as one network runs at a time.

## Building and testing

On a computer with a C compiler and Python 3, from this folder:

```
make test
```

It builds the core with the computer's port, runs the test, checks the settings' bytes against
`FRAMES.md` (`make test FRAMES=<path>` where it lies elsewhere); no maker's SDK is needed, only
NIC-SDK beside NIC-Agni, whose boot log both builds take (`NIC_SDK=<path>` where it lies elsewhere).

The BM20E's two programs are built by west, with west and Zephyr's Python packages from pip, and the
Matter SDK's (its `scripts/setup/requirements.build.txt` and `requirements.nrfconnect.txt`, with
`cryptography` and `intelhex` for Matter's factory data); the SDK, the Zephyr SDK's GCC 14 and GN
fetched once (some 3 GB on disk), never kept here; it reports the sizes:

```
tools/ncs.sh <folder>
make image-bm20e image-bm20e-matter NCS=<folder>
```

## What is filled

- **Filled:** the settings' layout, their values as they come and their ranges; the programs of a
  day, P1 to P4 as Watts 760's days, P5 to P8 by their changes on half hours, the week that names
  one for each day, Z and T by their changes, whatever runs in the same record, the set temperature
  following the program until it next changes; the holiday to the day it ends; the clock, its time
  zone, summer time by the EU's rule, the moon while it is lost; the heating: the hysteresis even
  about the set temperature, the relay reset at a start, the output off by hand, the open window,
  the daily test pulse, what runs for a time counted in the unit's own seconds, not by the clock;
  the sensor's fault, the last reading kept once and the output off after three; cooling, the
  heating turned over; the cells: the test at a start, their states, the relay reset before the
  unit sleeps, whether the cover is off or the cells are empty or bad, their own values taken anew
  after every opening of the cover, every pulse's dip, the headroom as a share of their own, the
  values that are open held as figures that only let the logic run; the events' log, its records in
  the flash's ring and its text for the phone; the boot log by NIC-SDK's `bootlog/`, each start's
  record at its beginning, when whole and at the run's end, a fault's reason and address kept in
  RAM through the restart that follows; the settings' copies in the flash with the password's key;
  the phone's frames, their reads, the signed writes and the window; the display, its screens and
  the menu, the buttons' holds and repeats, the frost's heat when off, the front light and the
  blink, the function button's raise and the gateway's hold, the fonts made by `tools/font.py` from
  DejaVu Sans; the alarms, one wake at the nearer, the ring stopped by a press or after 10 minutes;
  the network's items, the gateway's writes and the reports, Z and its copy; a Bluetooth listener's
  advertisement in BTHome v2, once a minute and at once where the set temperature, the output or
  the cells' low changed, sent three times by each port; DCF77, its hours and its decoding; the
  reset button's hold, with the front off too; joining a network and leaving it; the BM20E's port,
  the processor's side, Zigbee's radio, the two programs swapped by MCUboot at a change of network,
  and Thread's radio with Matter and its data model (`agni.zap`), the time and the zone from
  Matter's Time Synchronization; Identify, which blinks the display, on every radio; the setup code
  on the display at Thread's joining, its QR code by `core/qr.c`; On or Off to the bound devices on
  every radio.
- **Empty:** on Thread, the schedule T, which Matter's SDK does not keep (`../BM20E.md`, Open).
- **The USB cable:** the port tells the core that it is in (`port_cable`, `AGNI_CABLE`); the core
  judges no cells meanwhile and opens the phone's window on it, and with the front off the port
  stays awake while it is in. On the BM20E its serial port in `usb.c`, and MCUboot's serial
  recovery over USB with NIC-SDK's VBUS gate (`sysbuild/`, `sysbuild.cmake`): built, not tried on
  a unit.
