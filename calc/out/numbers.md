# NIC-Agni — the sums

Written by `calc/budget.py`; do not edit by hand. The sources and the assumptions
are named in the script. The maxima are those at 25 °C, the only ones the sheets
give for the module's sleep and for the display.

## The 3.3 V rail

| what | average, µA |
|---|---|
| asleep: Stop 2 with the clock, the crystal's drive | 4.650 |
| asleep: the low-power timer for the display's VCOM | 0.100 |
| a reading every 10 s, awake 2 ms | 0.850 |
| the sensor, powered from a pin for one measurement, at most | 0.230 |
| the sensor's decoupling capacitor, charged at each reading | 0.033 |
| the display, a whole rewrite every 60 s | 7.842 |
| the display's switch held on: the 1.5 MΩ from its gate to the rail | 2.200 |
| the front light, if fitted, 20.0 mA at most, 2 presses a day | 2.315 |
| the front light's MOSFET off, at most | 1.000 |
| the light sensor, its pin on through the light, at most | 0.059 |
| the phone window, 12 a year | 0.205 |
| the cells read every 10 s and watched through each pulse: the ADC, the N-channel MOSFET's gate | 0.026 |
| **the rail** | **19.51** |

## From the cells

| what | at 2.4 V, µA | at 2.1 V, µA |
|---|---|---|
| the rail through the converter, efficiency 85 % | 31.56 | 36.07 |
| the converter's own quiescent current, at most | 1.000 | 1.000 |
| the relay's coil, 6 pulses a day | 0.139 | 0.139 |
| the bridge asleep, at most | 0.055 | 0.055 |
| the polarity guard's gate, at most | 0.100 | 0.100 |
| the bridge driving the pulses, at most | 0.005 | 0.005 |
| the same: the divider and the P-channel MOSFET's gate, at 3.6 V | 0.023 | 0.023 |
| the cells' divider off: its two MOSFETs, at most | 2.000 | 2.000 |
| **total** | **34.9** | **39.4** |
| over a year, mAh | 306 | 345 |

## On a Zigbee network

| what | at 2.4 V, µA | at 2.1 V, µA |
|---|---|---|
| a wake to the parent every 7.5 s, awake 10 ms, 6.00 µA on the rail | 9.71 | 11.09 |
| **total, with the above** | **44.6** | **50.5** |
| over a year, mAh | 391 | 442 |
| the total on the chip's revision Y, its converter in bypass, the wake at 9.2 mA | 54.7 | 62.1 |
| a unit that only reports: a wake every 60 min instead | 0.020 | 0.023 |

## With a Bluetooth listener

| what | at 2.4 V, µA | at 2.1 V, µA |
|---|---|---|
| an advertisement every 60 s and 24 a day at once, each 3 advertising events of 14.3 µC and the processor awake 4 ms, 1.01 µA on the rail | 1.64 | 1.87 |
| **total, with the above** | **36.5** | **41.3** |
| over a year, mAh | 320 | 361 |

## How long the cells last

Two alkaline cells of 2000 mAh, less 3 % a year, at the current at 2.4 V;
two lithium cells of 3400 mAh, less 0.25 % a year, at the voltage they hold. The makers'
typical figures at 21 °C, read off their curves; no least capacity is given.

| the unit | alkaline, years | lithium, years |
|---|---|---|
| on no network | 5.5 | 14.1 |
| with a Bluetooth listener | 5.3 | 13.5 |
| on a Zigbee network | 4.4 | 11.2 |
| on a Zigbee network, the chip's revision Y | 3.7 | 9.2 |
| on a Zigbee network, 200 pulses a day | 4.1 | 9.8 |

## Switching most

| what | at 2.4 V, µA | at 2.1 V, µA |
|---|---|---|
| 200 pulses a day instead of 6, a unit beside a heater: the total | 39.6 | 44.1 |
| over a year, mAh | 347 | 386 |
| the same on a Zigbee network | 49.3 | 55.2 |
| over a year, mAh | 432 | 483 |

## The phone window at its most

| what | at 2.4 V, µA | at 2.1 V, µA |
|---|---|---|
| a unit played with: a window at its ceiling of 10 min every day instead of 12 a year, the radio receiving throughout: the total | 85.1 | 96.8 |
| over a year, mAh | 745 | 848 |

## Switched on in the menu

| what | at 2.4 V, µA | at 2.1 V, µA |
|---|---|---|
| the display's blink, once in 60 s, a whole rewrite more | 1.36 | 1.56 |

## The peak

| what | value |
|---|---|
| the rail: the processor in range 1 with the radio sending at +6 dBm, the sensor and the display at their most | 17.9 mA |
| the rail: the processor in range 1 with the front light, the sensor and the display at their most | 25.2 mA |
| the converter's input from the cells, the larger, at 2.1 V | 47 mA |
| the same at 1.62 V, the lowest input the converter runs at | 60 mA |
| the converter's input limit, typical alone | 100 mA |
| the radio and the light at once at 1.62 V, were they not kept apart | 91 mA |
| a coil pulse at −20 °C, coil −10 %, the bridge and the processor awake, from the cells | 132 mA |
| the peak, the coil, the radio and the light kept apart | 132 mA |
| all at once, were they not kept apart | 194 mA |

## The cells' reading

| what | value |
|---|---|
| the divider on for a reading, 256 samples at 0.305 Msps | 1.0 ms |
| a reading's charge at 3.6 V: the divider, the gates and their resistors, the ADC | 484 nC |
| the rail held by the converter's output capacitor alone, 13.6 µF, from 3.3 to 1.71 V, the processor awake | 4 ms |
| a coil pulse, the shortest | 20 ms |
| a pulse cut at 1.8 V, above the converter's highest stop, 1.68 V | 120 mV over it |

## The clock on VBAT

| what | value |
|---|---|
| the clock held by the 2 capacitors at VBAT, 13.6 µF each at their least, from 3.3 to 1.55 V at 0.505 µA | 94 s |
| the clock held by the 2 capacitors at VBAT, 17.7 µF each typical, from 3.3 to 1.55 V at 0.505 µA | 123 s |

## The relay's coil

| what | value |
|---|---|
| the coil's current at its rated 2.2 V, 23 °C | 100 mA |
| the same at −20 °C | 120 mA |
| the coil's voltage at the cells' end, 2.1 V, coil −10 %, bridge 1.05 Ω | 1.99 V |
| its margin over the set voltage, 1.65 V | 21 % |
| at 40 °C: the coil's voltage, the set voltage | 2.00 V, 1.76 V |
| its margin then | 14 % |
| the coil's voltage with fresh cells, 3.6 V | 3.44 V |
| the PWM's duty for a 2.2 V average then | 64 % |
