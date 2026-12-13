# NIC-Agni — the sums

Written by `calc/budget.py`; do not edit by hand. The sources and the assumptions
are named in the script. The maxima are those at 25 °C, the only ones the sheets
give for the module's sleep and for the display.

## The 3.3 V rail

| what | average, µA |
|---|---|
| asleep: Stop 2 with the clock, the crystal's drive | 4.650 |
| a reading every 10 s, awake 2 ms | 0.480 |
| the sensor, powered from a pin for one measurement, at most | 0.230 |
| the display, a whole rewrite every 60 s | 7.842 |
| the front light, if fitted, 20.0 mA at most, 2 presses a day | 2.315 |
| the front light's MOSFET off, at most | 1.000 |
| the light sensor, its pin on through the light, at most | 0.059 |
| the phone window, 12 a year | 0.205 |
| **the rail** | **16.78** |

## From the cells

| what | at 2.4 V, µA | at 2.1 V, µA |
|---|---|---|
| the rail through the converter, efficiency 85 % | 27.15 | 31.02 |
| the converter's own quiescent current, at most | 1.000 | 1.000 |
| the relay's coil, 6 pulses a day | 0.139 | 0.139 |
| the bridge asleep, at most | 0.055 | 0.055 |
| the bridge driving the pulses, at most | 0.005 | 0.005 |
| **total** | **28.3** | **32.2** |
| over a year, mAh | 248 | 282 |

## On a Zigbee network

| what | at 2.4 V, µA | at 2.1 V, µA |
|---|---|---|
| a wake to the parent every 7.5 s, awake 10 ms, 6.00 µA on the rail | 9.71 | 11.09 |
| **total, with the above** | **38.1** | **43.3** |
| over a year, mAh | 333 | 379 |
| a unit that only reports: a wake every 60 min instead | 0.020 | 0.023 |

## Switched on in the menu

| what | at 2.4 V, µA | at 2.1 V, µA |
|---|---|---|
| the display's blink, once in 60 s, a whole rewrite more | 1.36 | 1.56 |

## The peak

| what | value |
|---|---|
| the rail: the processor in range 1 with the radio sending at +6 dBm, the sensor and the display at their most | 16.2 mA |
| the rail: the processor in range 1 with the front light, the sensor and the display at their most | 23.5 mA |
| the converter's input from the cells, the larger, at 2.1 V | 43 mA |
| the same at 1.62 V, the lowest input the converter runs at | 56 mA |
| the converter's input limit, typical alone | 100 mA |
| the radio and the light at once at 1.62 V, were they not kept apart | 87 mA |
| a coil pulse at −20 °C, coil −10 %, the bridge and the processor awake, from the cells | 129 mA |
| the peak, the coil, the radio and the light kept apart | 129 mA |
| all at once, were they not kept apart | 190 mA |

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
