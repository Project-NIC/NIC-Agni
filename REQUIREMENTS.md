<div align="center">

# The requirements

**What it switches, what it measures, the power, the phone, the safety.**

↑ [NIC-Agni](README.md)

</div>

---

Ranges and orders of magnitude. What is not known is marked **open** and is not filled in by
guess.

## The use

- A room thermostat for a workshop or an office, where people would change the setting if they
  could.
- It is set once and then left for months; a change is rare.
- It switches a boiler's input for a room thermostat. Such inputs are of two kinds: a low voltage
  on newer boilers, and **230 VAC at 1–2 A** on the common ones; the contact serves both.

## What it switches

| what | range |
|---|---|
| the contact | a changeover, NO / COM / NC, free of the unit's own circuit |
| voltage and current | up to 230 VAC, 1–2 A; low voltages too |
| without power | **off**: a unit without its cells, or with empty ones, leaves the boiler off |

## What it measures

| quantity | range | accuracy |
|---|---|---|
| the room's temperature | indoors; the range **open** | some ±0.3 K without calibration; one offset set from the phone |
| how often | a reading every 10 s | a room changes over minutes |
| the cells' voltage | 1.8–3.6 V | enough to call them empty in time |

The operating temperature range of the unit is **open**.

## The power

- **Two AA cells:** alkaline, lithium (Li-FeS2) or rechargeable NiMH; cells that can be bought
  anywhere.
- **Years** on one set; the cells' own shelf life is the limit, not the unit.
- The unit works down to some **1.05 V a cell** (2.1 V the pair), which also keeps NiMH from deep
  discharge.

## What a person sees and presses

- **A display**, off until a button is pressed: the room's temperature, the set temperature and a
  few symbols. Readable in daylight without light of its own; a backlight may be fitted.
- **One main button:** a short press shows the display; a hold opens the phone's window; a long
  hold switches the output off.
- **One more button, if fitted:** a function set from the phone, such as a raise of the temperature
  for a while. Off as it comes.
- **No keypad and no code:** nothing at the unit changes the program.

## The phone

- Set up over Bluetooth LE from a page in Chrome or Edge, installed as an app so that it works
  without the internet.
- Phones with Android 6 or newer; Windows and macOS with Chrome or Edge; Linux with Chrome's
  experimental features on.
- What is set: the clock, a week's program, the temperatures, the sensor's offset, the second
  button, the password; what is read: the state, the cells, the events.

## The safety

- **A password** of 8 to 16 characters, never sent over the air; a few wrong tries lock the window
  for a while.
- **The window is opened only by the button** at the unit, and closes by itself.
- **Every event is kept with its time:** the box opened, the output switched off by hand, the
  second button pressed, the cells low.
- **The unit cannot be left on by a trick:** taking the cells out, opening the box or starting
  again leaves the output off.

## The housing

A solid box screwed to the wall, with security screws; the cells inside it. Its drawing is
**open**.

## The insulation

The contact may carry 230 VAC while a person changes the cells: the insulation between the contact
and everything else must meet the standard for such controls (IEC 60730-1). What it asks here is
**open**.
