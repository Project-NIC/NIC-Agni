# NIC-Agni — the sums

Written by `calc/budget.py`; do not edit by hand. The sources and the assumptions
are named in the script. The maxima are those at 25 °C, the only ones the sheets
give for the display; Nordic gives the processor's and the radio's currents as
typical figures alone.

## The 3.3 V rail

| what | average, µA |
|---|---|
| asleep: System ON with GRTC on the crystal, all the RAM kept, typical | 4.300 |
| the watchdog, running through the sleep, typical | 2.100 |
| a reading every 10 s, awake 2 ms | 0.480 |
| the sensor, powered from a pin for one measurement, at most | 0.230 |
| the sensor's decoupling capacitor, charged at each reading | 0.033 |
| the display, a whole rewrite every 60 s | 7.842 |
| the display's switch held on: the 1.5 MΩ from its gate to the rail | 2.200 |
| the front light, if fitted, 20.0 mA at most, 2 presses a day | 2.315 |
| the front light's MOSFET off, at most | 1.000 |
| the light sensor, its pin on through the light, at most | 0.059 |
| the piezo's bridge asleep, at most | 0.055 |
| the phone window, 12 a year | 0.151 |
| the cells read every 10 s and watched through each pulse: the ADC, the N-channel MOSFET's gate | 0.124 |
| **the rail** | **20.89** |

## From the cells

| what | at 2.4 V, µA | at 2.1 V, µA |
|---|---|---|
| the rail through the converter, efficiency 85 % | 33.79 | 38.62 |
| the converter's own quiescent current, at most | 1.000 | 1.000 |
| the relay's coil, 6 pulses a day | 0.139 | 0.139 |
| the bridge asleep, at most | 0.055 | 0.055 |
| the polarity guard's gate, at most | 0.100 | 0.100 |
| the bridge driving the pulses, at most | 0.005 | 0.005 |
| the same: the divider and the P-channel MOSFET's gate, at 3.6 V | 0.034 | 0.034 |
| the cells' divider off: its two MOSFETs, at most | 2.000 | 2.000 |
| **total** | **37.1** | **42.0** |
| over a year, mAh | 325 | 367 |

## On a Zigbee network

| what | at 2.4 V, µA | at 2.1 V, µA |
|---|---|---|
| a wake to the parent every 7.5 s, awake 10 ms, 4.40 µA on the rail | 7.12 | 8.13 |
| **total, with the above** | **44.2** | **50.1** |
| over a year, mAh | 388 | 439 |
| a unit that only reports: a wake every 60 min instead | 0.015 | 0.017 |

## With a Bluetooth listener

| what | at 2.4 V, µA | at 2.1 V, µA |
|---|---|---|
| an advertisement every 60 s and 24 a day at once, each 3 advertising events of 10.0 µC and the processor awake 4 ms, 0.67 µA on the rail | 1.09 | 1.24 |
| **total, with the above** | **38.2** | **43.2** |
| over a year, mAh | 335 | 378 |

## How long the cells last

Two alkaline cells of 2000 mAh, less 3 % a year, at the current at 2.4 V;
two lithium cells of 3400 mAh, less 0.25 % a year, at the voltage they hold. The makers'
typical figures at 21 °C, read off their curves; no least capacity is given.

| the unit | alkaline, years | lithium, years |
|---|---|---|
| on no network | 5.2 | 13.3 |
| with a Bluetooth listener | 5.1 | 12.9 |
| on a Zigbee network | 4.5 | 11.3 |
| on a Zigbee network, 200 pulses a day | 4.1 | 9.9 |

## Switching most

| what | at 2.4 V, µA | at 2.1 V, µA |
|---|---|---|
| 200 pulses a day instead of 6, a unit beside a heater: the total | 41.9 | 46.7 |
| over a year, mAh | 367 | 409 |
| the same on a Zigbee network | 49.0 | 54.9 |
| over a year, mAh | 429 | 481 |

## The phone window at its most

| what | at 2.4 V, µA | at 2.1 V, µA |
|---|---|---|
| a unit played with: a window at its ceiling of 10 min every day instead of 12 a year, the radio receiving throughout: the total | 74.0 | 84.0 |
| over a year, mAh | 648 | 736 |

## Switched on in the menu

| what | at 2.4 V, µA | at 2.1 V, µA |
|---|---|---|
| the display's blink, once in 60 s, a whole rewrite more | 1.36 | 1.56 |
| an alarm rung 60 s a day at full volume, the piezo and its bridge at their most | 17.52 | 20.03 |

## The peak

| what | value |
|---|---|
| the rail: the processor running with the radio sending at +8 dBm, the sensor and the display at their most | 13.9 mA |
| the rail: the processor running with the front light, the sensor and the display at their most | 23.0 mA |
| the rail: the processor running with the alarm ringing, the piezo and its bridge, the light at 10 %, the sensor and the display at their most | 20.6 mA |
| the converter's input from the cells, the larger, at 2.1 V | 42 mA |
| the same at 1.62 V, the lowest input the converter runs at | 55 mA |
| the converter's input limit, typical alone | 100 mA |
| the radio and the light at once at 1.62 V | 81 mA |
| the radio and the alarm with the light at 10 % at once at 2.1 V | 58 mA |
| the same at 1.62 V | 75 mA |
| the coil's current at −20 °C, coil −10 %, at most, from 2.3 V up | 132 mA |
| that pulse, the bridge and the processor awake, from the cells at 2.3 V | 140 mA |
| the peak, the coil, the radio and the light kept apart | 140 mA |
| all at once, were they not kept apart | 192 mA |

## The cells' reading

| what | value |
|---|---|
| the divider on for a reading, 256 samples at 0.29 Msps | 1.5 ms |
| a reading's charge at 3.6 V: the divider, the gates and their resistors, the ADC | 1555 nC |
| the rail held by its capacitors alone at their least, 86 µF, from 3.3 to 1.7 V, the processor awake | 46 ms |
| a coil pulse, the shortest | 20 ms |
| a pulse cut at 1.8 V, above the converter's highest stop, 1.68 V | 120 mV over it |

## The clock through a change of cells

| what | value |
|---|---|
| System OFF held by the rail's 2 capacitors, 36 µF each at their least, from 3.3 to 1.7 V at 3 µA | 38 s |
| System OFF held by the rail's 2 capacitors, 45 µF each typical, from 3.3 to 1.7 V at 3 µA | 48 s |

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
