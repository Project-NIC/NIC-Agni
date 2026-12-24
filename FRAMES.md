<div align="center">

# The frames

**What goes between the phone's page and the unit, byte by byte.**

↑ [NIC-Agni](README.md)

</div>

---

The page is a web page using Web Bluetooth, or Web Serial or WebUSB on the USB cable
([`PRINCIPLE.md`](PRINCIPLE.md#the-phone)). It and the unit speak through one transfer: two
channels, one form of frame, and a number in its header that says what the data are. Something new
takes a new number; the frame stays. The cable carries the same frames
([Over the cable](#over-the-cable)).

## The channels

| channel | who sends | the attribute |
|---|---|---|
| to the unit | the page: reads asked, settings and commands written | written |
| from the unit | the unit: the data asked, answers | notified |

- **Both in a service of the unit's own:** the service d6f30001-7393-4a87-a84a-d79b32975f20, the
  characteristic written to the unit d6f30002-…, the one notified from it d6f30003-…, the rest of
  the UUID the same.
- **A frame is at most 20 B,** so that it passes on any phone with Bluetooth 4.0: there an
  attribute's value carries 20 B, the default ATT MTU of 23 B (the Bluetooth Core Specification
  5.4, Vol 3, Part G, table 5.1) less the 3 B of the opcode and the handle (Part F, tables 3.32 and
  3.38).
- **Numbers are little-endian,** as in the boot log.

## The frame

| byte | field |
|---|---|
| 0 | the operation: 1 read, 2 a part, 3 the end, 4 an error |
| 1 | the item: what the data are ([the items](#the-items)) |
| 2 | the part's number, from 0, going round from 255 to 0 |
| 3–19 | the data, at most 17 B |

- **To read,** the page sends a read of an item, without data; the unit sends the item's parts and
  then the end.
- **The end from the unit** carries the item's length, u32, and its CRC-32 (IEEE's, as zlib's
  `crc32`), so that the page knows it has the whole.
- **To write,** the page sends the parts and then the end, which carries the signature, 16 B
  ([the signature](#the-signature)). The unit checks it over the whole item and only then takes the
  item, at once: half an item, or a part slipped in, is never taken. It answers with its own end,
  the length and the CRC of what it took, or with an error.
- **A part carries 1 to 17 B,** the last as many as remain; a frame is as long as its part.
- **A read or a write begun ends the read being sent,** and an error ends it too.
- **An error** carries its code, u8, and with code 3 the seconds left, u16:

| code | meaning |
|---|---|
| 1 | the item is not read, or not written, this way |
| 2 | a wrong signature |
| 3 | the window locked |
| 4 | the item's length or contents wrong |
| 5 | an operation or an item not known |

## The items

| number | item | read | written |
|---|---|---|---|
| 0 | the state ([below](#the-state)) | yes | no |
| 1 | the settings, the table of [`PRINCIPLE.md`](PRINCIPLE.md#the-settings) but Z and T, which are the gateways', 182 B ([below](#the-settings)) | yes | signed |
| 2 | the password: its key, 32 B, and the salt, 16 B of random bytes the page added to the password; the unit keeps both | no | signed |
| 3 | the events' log, as text ([below](#the-events-log)) | yes | no |
| 4 | the boot log: its records of 64 B whose CRC holds, as NIC-SDK's [`BOOTLOG.md`](https://github.com/Project-NIC/NIC-SDK/blob/main/BOOTLOG.md) has every unit give them; the page writes `BOOT.LOG` from them with Agni's names ([`BM20E.md`](BM20E.md#the-port)) | yes | no |
| 5 | the dips kept, the oldest first, 10 B each: the time, UTC, u32, seconds since 1970; the bottom and the peak, u16, mV; the temperature, i16, 0.01 °C | yes | no |
| 6 | the clock: UTC, u32, seconds since 1970; the time zone is in the settings | no | signed |
| 7 | a command, u8: 1 a restart into the loader, 2 a factory reset, 3 the output switched off by hand back on | no | signed |
| 8 | the greeting: the protocol's version, u8; the firmware's version, 3 × u8; the version of the settings' bytes, u8; the salt, 16 B; the challenge, 16 B, new at each read | yes | no |

The page reads the greeting first. It leaves by disconnecting.

## The signature

- **The key** is PBKDF2 with HMAC-SHA-256 of the password and the salt, 600 000 rounds, 32 B, worked
  out by the page, whose browser has it (Web Crypto, run in Chromium by the page's test). The
  password goes in as UTF-8 in Unicode's NFC form and has at least 8 characters. The unit keeps the
  key and the salt alone, never the password, and works out nothing slow. The rounds are OWASP's
  figure for PBKDF2 with HMAC-SHA-256 (its Password Storage Cheat Sheet); how long they take on a
  slow phone is **open**. The 8 characters are the least NIST's SP 800-63B allows a password
  (revision 4, which asks 15 of one that stands alone; here the hold at the unit stands beside it).
- **Each write's end** carries the first 16 B of HMAC-SHA-256 keyed by the key, over the
  challenge, a counter, the item's number, its length and its bytes. The challenge comes with the
  greeting; the counter, u32, starts at 0 with each greeting and rises with each write taken, so
  that no signature serves twice.
- **Why each write:** into a Bluetooth LE connection without encryption a stranger can slip
  packets (Cayre et al., InjectaBLE, IEEE/IFIP DSN 2021; the Bluetooth SIG: Core 4.0 to 5.2,
  links without encryption), so a login once a connection would not hold. A signature over each
  write does, without pairing.
- **A wrong signature is a wrong try;** after three the window locks for 10 minutes, and every
  frame meanwhile is answered by error 3.
- **What is read is no secret:** someone listening hears it.
- **A unit without a password,** as it comes and after a factory reset, has a key and a salt of
  zeros: the greeting's salt of zeros says so, and the page signs with the key of zeros. Whoever
  opens the window at the unit can then set it, and its first password.
- **A new password** is item 2 written, signed with the key before it, the first one with the key of
  zeros. A key and a salt of zeros written take the password off.
- **Whoever listens while a password is set or changed hears the new key,** which goes in item 2 as
  it is, and can sign with it afterwards; the reset button behind the cells' cover clears it
  ([`PRINCIPLE.md`](PRINCIPLE.md#the-settings)). Keeping it from a listener wants a key agreed over
  the air or Bluetooth's pairing, and the unit has neither.

## The state

Item 0, 17 B:

| bytes | field |
|---|---|
| 0–1 | the room's temperature, i16, 0.01 °C; 0x8000 while the sensor gives no reading |
| 2–3 | the humidity, u16, 0.01 % |
| 4–5 | the set temperature, i16, 0.01 °C |
| 6 | the output: bit 0 heating or cooling; bit 1 switched off by hand; bit 2 a raise or a hold running |
| 7 | the cells' state: 0 strong, 1 medium, 2 weak, 3 empty, 4 bad |
| 8–9 | the cells' voltage at rest, u16, mV |
| 10–11 | the headroom under the coil, i16, mV |
| 12–15 | the unit's clock, UTC, u32, seconds since 1970; 0 not set |
| 16 | the network: 0 none, 1 Zigbee joined, 2 Zigbee not joined, 3 a Bluetooth listener, 4 Thread joined, 5 Thread not joined |

## The settings

Item 1, 182 B; one byte a setting, then the programs P5 to P8, then two more settings. The flash
keeps the same bytes, and byte 0 names their layout.

| byte | what |
|---|---|
| 0 | the layout's version: 6 |
| 1 | the mode: 0 the program, 1 the sun, 2 the moon, 3 the snowflake, 4 a holiday, which holds byte 46 until the day of bytes 47 to 49 begins and then goes back to 0 by itself; not while cooling |
| 2 | the sun's temperature, u8, by 0.5 °C: 10 to 60, 5 to 30 °C |
| 3 | the moon's temperature, as byte 2 |
| 4 | the snowflake's temperature, u8, by 0.5 °C: 10 to 34, 5 to 17 °C |
| 5 | the hysteresis, ± about the set temperature, u8, by 0.1 °C: 1 to 50, ±0.1 to ±5 °C |
| 6 | the sensor's offset, i8, by 0.1 °C: −30 to 30, ±3 °C |
| 7 | the lowest temperature of *within limits*, as byte 2 |
| 8 | the highest temperature of *within limits*, as byte 2 |
| 9 | the buttons' rights: 0 free, 1 within limits, 2 locked |
| 10 | the temperature shown: 0 by 0.1 °C, 1 by 0.25, 2 by 0.5, 3 by 1 |
| 11 | the units: 0 °C, 1 °F |
| 12 | the clock's hours: 0 24, 1 12 |
| 13 | the time zone, i8, whole hours from UTC: −12 to 14 |
| 14 | summer time: 0 off, 1 auto |
| 15 | the front light: 0 off, 1 at each press, 2 below the threshold |
| 16 | its brightness, u8, by 10 %: 1 to 10 |
| 17 | *dynamic*: 0 off, 1 on |
| 18 | its threshold, u8, lux |
| 19 | how long it lights, u8, s |
| 20 | the blink: 0 off, 1 on |
| 21 | the open window: 0 off, 1 on |
| 22 | the function button: 0 off, 1 on; its raise in bytes 50 and 51 |
| 23 | the output: 0 heating, 1 a thermometer, 2 cooling |
| 24 | the network: 0 none, 1 Zigbee, 2 a Bluetooth listener, 3 Thread with Matter |
| 25 | DCF77: 0 off, 1 on |
| 26 | the first alarm: 0 off, 1 on |
| 27 | its days: bit 0 Monday to bit 6 Sunday |
| 28 | its hour, 0 to 23 |
| 29 | its minute, 0 to 59 |
| 30 | the second alarm: 0 off, 1 on |
| 31 | its days, as byte 27 |
| 32 | its hour |
| 33 | its minute |
| 34 | the alarms' sound, one for both: 0 to 7 |
| 35 | its volume: 1 to 4, or 5 rising from 1 to 4 |
| 36 | what runs in the program's mode: 0 the week of bytes 38 to 44, 1 Z, 2 T |
| 37 | when the output is off: 0 nothing, 1 the snowflake against frost, heating only |
| 38–44 | the week: the program of each day from Monday, 0 to 7 for P1 to P8 |
| 45 | the holiday's days as last set: 1 to 99 |
| 46 | the holiday's temperature, as byte 2; 24 as it comes, 12 °C |
| 47 | the day a holiday ends, its year from 2000: 0 to 99 |
| 48 | its month, 1 to 12 |
| 49 | its day, 1 to 31; the program runs again from the start of this day by the unit's clock |
| 50 | the raise's and the hold's time, hours: 1 to 24 |
| 51 | the function button's raise, u8, by 0.5 °C: 1 to 10, 0.5 to 5 °C |
| 52–179 | P5 to P8, 32 B each: 8 changes of 4 B, a day's. A change is its minute of the day, u16, on a half hour, then what it sets, u16: 0x7FFE the sun, 0x7FFF the moon. An unused change has 0xFFFF as its minute. A program's changes come each later than the one before, the unused ones last; a write that breaks this is refused |
| 180 | the front light while an alarm rings: 0 off, 1 blinking, 2 lit |
| 181 | the snooze: 0 none, or 5, 10 or 15 minutes |

## The window

- **Opened by a hold at the unit** ([`PRINCIPLE.md`](PRINCIPLE.md#the-buttons)): the page connects
  within its 2 minutes. The connection lasts while frames come, and ends 2 minutes after the last,
  when the page disconnects, or 10 minutes after the window opened, whatever comes; another window
  wants another hold at the unit. A page left open thus costs no more than one window; a window at
  its ceiling every day would double a unit's draw
  ([`calc/out/numbers.md`](calc/out/numbers.md#the-phone-window-at-its-most)). A phone that connects
  and writes nothing is let go as the window ends.
- **The unit advertises only while the window is open,** connectable, as "Agni" with the
  service's UUID, every 80 to 100 ms, and again once a phone has left; the address is the module's
  own.
- **The connection idles between frames,** at the interval the phone chose. The data are small, the
  whole settings 182 B in 11 frames and their end, so what costs is the idle connection, not the
  transfer: the unit is to ask the phone, by Bluetooth LE's connection parameter update, for a long
  interval between frames and a short one while they come. That is not built; the intervals, and
  whether Chrome on Android and Windows grants them, are **open**.

## Over the cable

- **The unit's serial port on USB,** a CDC ACM port, carries both channels: the page writes the
  frames to the unit on it and reads the unit's from it. Its speed is USB's: the baud rate is not
  used.
- **The page reaches the port** by Web Serial on a computer, and over WebUSB on an Android phone,
  whose Chrome reaches no USB serial port by Web Serial: there the page sends what a computer's
  driver sends, the control interface's line coding and DTR (USB CDC 1.1, 6.2.12 and 6.2.14), and
  takes the data interface's two bulk endpoints (`page/usbserial.js`).
- **Each frame as SLIP sends it** (RFC 1055): 0xC0 before it and after it, a 0xC0 in it as 0xDB
  0xDC and a 0xDB as 0xDB 0xDD. What lies between two 0xC0 is taken where it is 3 to 20 B, and
  dropped otherwise. The page drops what comes in the first 200 ms after it opens the port, which
  the unit may have queued before.
- **The window is open while the cable is in,** with no hold at the unit and no time limit: the
  page connects and leaves at any time, and its greeting starts the signatures' count anew as over
  Bluetooth. A window over Bluetooth ends as the cable comes, and none opens while it is in; the
  lock after three wrong tries holds on the cable too.

## The updates

- **Command 1 restarts the unit into its loader, MCUboot,** after a signed command alone, 200 ms
  after the unit's end to it, the relay reset first, as an update broken off would leave the unit
  there. Over the cable the page then writes both programs to MCUboot's serial recovery, which
  waits 3 s for them with the cable in: SMP in base64 lines, as MCUboot's `boot_serial.c` reads
  them, image 1 into the first slot and image 2 into the second, in either order, then MCUboot's
  restart ([`BM20E.md`](BM20E.md#the-port)). A program comes over the cable alone, never over
  Bluetooth ([`WHY.md`](WHY.md#the-link-to-the-phone)).

## The events' log

Item 3: an event a line, the oldest first, each ended by a line feed; a line is `key=value` pairs
with one space between two, the keys always in this order, a key not known left out, as NIC-SDK's
boot log writes its text. The flash keeps a record of 64 B an event, with its number and a CRC-32;
a record whose check fails gives no line ([`PRINCIPLE.md`](PRINCIPLE.md#the-flash)).

| key | written |
|---|---|
| `n` | the record's number, from 1 |
| `utc` | `2026-12-15T06:00:00Z`; left out while the clock is lost |
| `event` | the event's word, below |
| the event's own keys | below |

| event | what | its own keys |
|---|---|---|
| `lid` | the lid opened | — |
| `output_off`, `output_on` | the output off by hand, and that cancelled | — |
| `function_button` | a press of the function button | — |
| `rights` | the buttons' rights changed | `rights=` `free`, `limits` or `locked` |
| `network` | a network joined, or left | `network=` `zigbee`, `thread`, `listener`, or `none` where it left |
| `cells` | the cells' own values when put in, and again as the lid closes on the same cells | `rest=3200mV coil=3100mV r=789mohm temp=21.25C` |
| `cells_weak`, `cells_empty`, `cells_bad`, `pulse_cut` | the cells' events, with the last dip | `bottom=2290mV peak=3000mV temp=21.25C` |
| `clock_lost` | the clock lost at a start | — |
| `factory_reset` | the factory reset | — |

```log
n=41 utc=2026-12-15T06:00:00Z event=lid
n=42 utc=2026-12-15T06:01:12Z event=cells rest=3200mV coil=3100mV r=789mohm temp=21.25C
n=43 utc=2026-12-15T06:20:00Z event=output_off
```

## Open

- how long PBKDF2's 600 000 rounds take on a slow phone,
- the connection's intervals, asked for by the unit: not built.
