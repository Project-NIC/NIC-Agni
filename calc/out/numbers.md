# NIC-Agni — the sums

Written by `calc/budget.py`; do not edit by hand. The sources and the assumptions
are named in the script.

## The current drawn

| what | average, µA |
|---|---|
| asleep: Stop 2 with the clock, the crystal's drive, BOR1, the bridge | 3.955 |
| a reading every 10 s, awake 2 ms | 0.380 |
| the sensor, powered from a pin for one measurement, at most | 0.230 |
| the phone window, 12 a year | 0.361 |
| the relay, 6 pulses a day | 0.139 |
| the display with the backlight, 2 presses a day | 1.158 |
| **total** | **6.22** |

Over a year: **55 mAh** from the two cells in series.

## On a Zigbee network

| what | average, µA |
|---|---|
| a wake to the parent every 7.5 s, awake 10 ms | 12.267 |
| **total, with the above** | **18.49** |
| a unit that only reports: a wake every 60 min instead | 0.026 |

Over a year with a wake every 7.5 s: **162 mAh**.

## The relay's coil

| what | value |
|---|---|
| the coil's current at its rated 2.2 V | 100 mA |
| the coil's voltage at the cells' end, 2.1 V, coil −10 %, bridge 1.05 Ω | 1.99 V |
| its margin over the set voltage, 1.65 V | 21 % |
| the coil's voltage with fresh cells, 3.6 V | 3.44 V |
| the PWM's duty for a 2.2 V average then | 64 % |
