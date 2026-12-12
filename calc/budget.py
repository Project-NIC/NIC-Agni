#!/usr/bin/env python3
"""NIC-Agni: the sums the pages cite — the current drawn, the relay's coil, the sensor's error.

Run from the repository's root: python3 calc/budget.py
It writes calc/out/numbers.md. Every figure below names its source; an ASSUMPTION is a number
chosen here, to be replaced by a measurement on a built unit.
"""

import math
import os

# --- the supply: two AA cells straight on the processor ---------------------------------------
V_BAT_MAX = 3.6     # V, the processor's highest operating supply (ST DS11929 Rev 18, table 24)
V_BAT_END = 2.1     # V, where the firmware calls the cells empty: above BOR1's falling threshold,
#                     1.96-2.04 V (DS11929 table 35), and above 2.0 V for the LCD's step-up
#                     (DS11929 3.7.2, 3.18)

# --- asleep ------------------------------------------------------------------------------------
I_STOP2_RTC_UA = 2.55   # uA, Stop 2, RTC on the 32.768 kHz crystal, 3.6 V, 25 C (DS11929 table 43)
I_BOR1_UA = 1.1         # uA typ., a BOR level above BOR0 (DS11929 table 35; 1.6 max)
I_DRV_SLEEP_UA = 0.055  # uA, DRV8210 asleep, the top of its typical range at VM 5 V (TI SLVSFY8B)

# --- each wake: the temperature read -----------------------------------------------------------
T_WAKE_S = 10.0         # s, a reading every 10 s
T_AWAKE_S = 0.002       # s, ASSUMPTION: awake 2 ms a reading
I_RUN_MA = 1.9          # mA, Run, range 2, 16 MHz, from flash, 3.3 V, 25 C (DS11929 table 37)
T_NTC_S = 0.001         # s, ASSUMPTION: the divider powered 1 ms a reading
R_NTC_25 = 10e3         # ohm, the NTC at 25 C (Murata NCP15XH103F03RC, sheet to read)
R_REF = 10e3            # ohm, the 0.1 % resistor beside it

# --- the phone window --------------------------------------------------------------------------
T_BLE_S = 120.0         # s, the window opened by the button
I_BLE_MA = 7.9          # mA, receiving, SMPS not used, 3.3 V (DS11929 table 30): the worst case
N_BLE_YEAR = 12         # ASSUMPTION: windows a year

# --- the relay ---------------------------------------------------------------------------------
R_COIL = 22.0           # ohm +-10 %, TE PE014F02, coil code F02 (TE/Schrack PE bistable, Rev. 0717)
V_COIL_RATED = 2.2      # V, rated (same sheet)
V_COIL_SET = 1.65       # V, set and reset voltage (same sheet)
T_PULSE_S = 0.020       # s, the shortest energization (same sheet)
R_DRV = 1.05            # ohm, DRV8210 high side + low side, the larger of its packages (SLVSFY8B)
N_PULSES_DAY = 6        # ASSUMPTION: switchings a day

# --- the display -------------------------------------------------------------------------------
N_PRESS_DAY = 2         # ASSUMPTION: presses a day
T_SHOW_S = 5.0          # s, the display shown after a press
I_LCD_UA = 3.0          # uA, the LCD's step-up at VDD 2.2 V, no glass (DS11929 table 88)
I_LIGHT_MA = 10.0       # mA, ASSUMPTION: the backlight, if fitted; its LED and driver are open

# --- the network: a Zigbee end device, only when the unit is joined to one ---------------------
T_POLL_S = 7.5          # s, ASSUMPTION: a wake to the parent every 7.5 s, under the 7.68 s a parent
#                         holds a message (Silicon Labs, Zigbee, End Devices and Polling)
T_POLL_AWAKE_S = 0.010  # s, ASSUMPTION: awake 10 ms a wake; ST's own figure is to read
I_POLL_MA = 7.9         # mA, receiving, SMPS not used, 3.3 V (DS11929 table 30): the worst case
T_ALIVE_S = 3600.0      # s, ASSUMPTION: a unit that only reports, once an hour

# --- the sensor --------------------------------------------------------------------------------
B = 3380.0              # K, the NTC's B25/50 (Murata NCP15XH103F03RC, sheet to read)
B_TOL = 0.01            # +-1 % (same, to read)
R_TOL = 0.01            # +-1 % at 25 C (same, to read)
REF_TOL = 0.001         # the reference resistor, +-0.1 %
T_ROOM_C = 20.0         # C, where the error is worked out

YEAR_S = 365.0 * 24 * 3600


def mah_year(avg_ua):
    return avg_ua * YEAR_S / 3600.0 / 1000.0


def main():
    rows = []

    # asleep
    sleep_ua = I_STOP2_RTC_UA + I_BOR1_UA + I_DRV_SLEEP_UA
    rows.append(("asleep: Stop 2 with the clock, BOR1, the bridge", sleep_ua))

    # the readings
    read_ua = I_RUN_MA * 1000 * T_AWAKE_S / T_WAKE_S
    rows.append(("a reading every 10 s, awake 2 ms", read_ua))
    i_ntc_ma = V_BAT_MAX / (R_NTC_25 + R_REF) * 1000
    ntc_ua = i_ntc_ma * 1000 * T_NTC_S / T_WAKE_S
    rows.append(("the NTC's divider, 1 ms a reading", ntc_ua))

    # the phone window, the relay, the display: as averages over a year
    ble_ua = I_BLE_MA * 1000 * T_BLE_S * N_BLE_YEAR / YEAR_S
    rows.append((f"the phone window, {N_BLE_YEAR} a year", ble_ua))
    i_coil_ma = V_COIL_RATED / R_COIL * 1000
    relay_ua = i_coil_ma * 1000 * T_PULSE_S * N_PULSES_DAY / 86400
    rows.append((f"the relay, {N_PULSES_DAY} pulses a day", relay_ua))
    lcd_ua = (I_LCD_UA + I_LIGHT_MA * 1000) * T_SHOW_S * N_PRESS_DAY / 86400
    rows.append((f"the display with the backlight, {N_PRESS_DAY} presses a day", lcd_ua))

    total_ua = sum(r[1] for r in rows)

    # on a Zigbee network
    poll_ua = I_POLL_MA * 1000 * T_POLL_AWAKE_S / T_POLL_S
    alive_ua = I_POLL_MA * 1000 * T_POLL_AWAKE_S / T_ALIVE_S
    net_ua = total_ua + poll_ua

    # the coil at the cells' end, the coil's resistance at its lowest
    r_low = R_COIL * 0.9
    v_coil_end = V_BAT_END * r_low / (r_low + R_DRV)
    margin_end = v_coil_end / V_COIL_SET - 1
    # the PWM's duty that keeps the coil's average at its rated voltage with fresh cells
    v_coil_full = V_BAT_MAX * R_COIL / (R_COIL + R_DRV)
    duty_full = V_COIL_RATED / v_coil_full

    # the NTC's error at the room's temperature
    t = T_ROOM_C + 273.15
    t0 = 25.0 + 273.15
    alpha = B / t ** 2                      # 1/K, the relative change of R per kelvin
    err_r = R_TOL / alpha
    err_ref = REF_TOL / alpha
    err_b = abs(1 / t - 1 / t0) * B * B_TOL / alpha
    err_sum = err_r + err_ref + err_b
    err_rss = math.sqrt(err_r ** 2 + err_ref ** 2 + err_b ** 2)

    out = []
    out.append("# NIC-Agni — the sums")
    out.append("")
    out.append("Written by `calc/budget.py`; do not edit by hand. The sources and the assumptions")
    out.append("are named in the script.")
    out.append("")
    out.append("## The current drawn")
    out.append("")
    out.append("| what | average, µA |")
    out.append("|---|---|")
    for name, ua in rows:
        out.append(f"| {name} | {ua:.3f} |")
    out.append(f"| **total** | **{total_ua:.2f}** |")
    out.append("")
    out.append(f"Over a year: **{mah_year(total_ua):.0f} mAh** from the two cells in series.")
    out.append("")
    out.append("## On a Zigbee network")
    out.append("")
    out.append("| what | average, µA |")
    out.append("|---|---|")
    out.append(f"| a wake to the parent every {T_POLL_S:g} s, awake {T_POLL_AWAKE_S * 1000:.0f} ms "
               f"| {poll_ua:.3f} |")
    out.append(f"| **total, with the above** | **{net_ua:.2f}** |")
    out.append(f"| a unit that only reports: a wake every {T_ALIVE_S / 60:.0f} min instead | "
               f"{alive_ua:.3f} |")
    out.append("")
    out.append(f"Over a year with a wake every {T_POLL_S:g} s: **{mah_year(net_ua):.0f} mAh**.")
    out.append("")
    out.append("## The relay's coil")
    out.append("")
    out.append("| what | value |")
    out.append("|---|---|")
    out.append(f"| the coil's current at its rated {V_COIL_RATED} V | {i_coil_ma:.0f} mA |")
    out.append(f"| the coil's voltage at the cells' end, {V_BAT_END} V, coil −10 %, "
               f"bridge {R_DRV} Ω | {v_coil_end:.2f} V |")
    out.append(f"| its margin over the set voltage, {V_COIL_SET} V | {margin_end * 100:.0f} % |")
    out.append(f"| the coil's voltage with fresh cells, {V_BAT_MAX} V | {v_coil_full:.2f} V |")
    out.append(f"| the PWM's duty for a {V_COIL_RATED} V average then | "
               f"{duty_full * 100:.0f} % |")
    out.append("")
    out.append("## The sensor's error at 20 °C")
    out.append("")
    out.append("| from | error, K |")
    out.append("|---|---|")
    out.append(f"| the NTC's resistance, ±{R_TOL * 100:.0f} % | {err_r:.2f} |")
    out.append(f"| its B, ±{B_TOL * 100:.0f} % | {err_b:.2f} |")
    out.append(f"| the reference resistor, ±{REF_TOL * 100:.1f} % | {err_ref:.3f} |")
    out.append(f"| **all at their worst** | **{err_sum:.2f}** |")
    out.append(f"| as a root sum of squares | {err_rss:.2f} |")
    out.append("")
    out.append(f"The NTC changes by {alpha * 100:.2f} % per kelvin at 20 °C.")
    out.append("")

    os.makedirs(os.path.join("calc", "out"), exist_ok=True)
    with open(os.path.join("calc", "out", "numbers.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(out))
    print("\n".join(out))


if __name__ == "__main__":
    main()
