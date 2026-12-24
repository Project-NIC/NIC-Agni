#!/usr/bin/env python3
"""NIC-Agni: the sums the pages cite — the current drawn, the peak and the relay's coil.

Run from the repository's root: python3 calc/budget.py
It writes calc/out/numbers.md. Every figure below names its source; an ASSUMPTION is a number
chosen here, to be replaced by a measurement on a built unit.
"""

import os

# --- the supply: a buck-boost converter makes 3.3 V from two AA cells --------------------------
V_RAIL = 3.3            # V, the converter's output: the module, the sensor and the display
ETA = 0.85              # ASSUMPTION: the converter's efficiency, below its typical > 90 % at a
#                         10 uA load (TI TPS63900, SLVSET3D, 1 Features; Figure 8-7, VO 3.3 V);
#                         TI gives no minimum
I_Q_UA = 1.0            # uA, the converter's quiescent current into VIN, at most (SLVSET3D, 6.5)
V_BAT_MID = 2.4         # V, the cells half spent, 1.2 V a cell
V_BAT_END = 2.1         # V, where the firmware calls the cells empty, so that the relay's coil
#                         keeps its margin (below); the converter itself runs down to its
#                         undervoltage lockout, 1.62-1.68 V falling (SLVSET3D, 6.5)
V_BAT_MAX = 3.6         # V, ASSUMPTION: two fresh lithium cells, 1.8 V each, open circuit; the
#                         Energizer L91 sheet gives it only as a chart (L91GL0618)

# --- asleep, on the rail -----------------------------------------------------------------------
I_SLEEP_UA = 4.3        # uA, System ON, woken by a pin and by GRTC on the 32 kHz crystal, 512 KB
#                         of RAM kept: typical, no maximum given (Nordic nRF54LM20A datasheet
#                         v1.0, 11.2.1.1); the display's VCOM from GRTC by DPPI, its cost not given
I_WDT_UA = 3.2 - 1.1    # uA, the watchdog, which runs on through that sleep: the sleep with it on
#                         the crystal (11.2.1.11) less the same sleep without it, 32 KB of RAM
#                         kept in both (11.2.1.1; table 90): typical, no maximum given

# --- each wake: the temperature read -----------------------------------------------------------
T_WAKE_S = 10.0         # s, a reading every 10 s
T_AWAKE_S = 0.002       # s, ASSUMPTION: awake 2 ms a reading
I_RUN_MA = 2.4          # mA, the processor running CoreMark at 128 MHz from the RRAM, its cache
#                         on: typical, no maximum given (11.2.1.4)
I_SHT_UP_UA = 50.0      # uA, Sensirion SHT45 powering up (SHT4x datasheet V7.3, table 4)
T_SHT_UP_S = 0.001      # s, its power-up time at most (same, table 5)
I_SHT_MEAS_UA = 500.0   # uA, measuring, at most (table 4)
T_SHT_MEAS_S = 0.0045   # s, a measurement of medium repeatability, at most (table 5)
C_SHT_NF = 100.0        # nF, the sensor's decoupling capacitor, charged from its pin at each
                        # reading (PARTS.md, decoupling)

# --- the display: Kyocera TN0227ANVNANN-GN00, always showing -----------------------------------
I_LCD_STB_UA = 7.0      # uA, a still picture, VCOM inverted every second, 25 C, at most
#                         (Kyocera TQ3C-8EAF0-E1YCA08-00, 6-1, IDD_stb)
I_LCD_OPR_UA = 57.5     # uA, the whole screen rewritten every second, 25 C, at most (same, IDD_opr)
T_REWRITE_S = 60.0      # s, ASSUMPTION: one whole rewrite a minute at most
R_LCD_GATE = 1.5e6      # ohm, from the gate of the display's switch to the rail: it holds the
#                         switch off while the pin floats, and the pin holds the gate low
#                         against it all the time the display is on
T_BLINK_S = 60.0        # s, the display's blink, if switched on: inverted and back, the second
#                          rewrite being the minute's own, so one whole rewrite more
# the front light and the light sensor: not fitted, the sums take them fitted
I_LIGHT_MA = 20.0       # mA, ASSUMPTION: the most the front light's LEDs may take at full duty;
#                         the light itself, made or bought, is open
I_FET_OFF_UA = 1.0      # uA, its MOSFET off, at most, VDS 30 V, 25 C (AOS AO3400A, Rev 3.1; 5 uA
#                         at 55 C; at 3.3 V the sheet gives nothing)
I_OPT_UA = 2.5          # uA, TI OPT3001, the light sensor, converting in the dark, at most
#                         (SBOS681C, 6.5); 3.7 typical at full scale, no maximum given
T_OPT_S = 0.113         # s, a reading at most: 110 ms and 3 ms (same, note 5)
T_LIGHT_S = 5.0         # s, the light on after a short press
N_PRESS_DAY = 2         # ASSUMPTION: short presses a day

# --- the phone window --------------------------------------------------------------------------
T_BLE_S = 120.0         # s, the window opened by the button
I_BLE_MA = 3.3          # mA, the radio receiving, Bluetooth LE at 1 Mbps, on the 32 MHz crystal:
#                         typical, no maximum given (11.2.1.6)
N_BLE_YEAR = 12         # ASSUMPTION: windows a year
T_BLE_MOST_S = 600.0    # s, the window's ceiling, whatever comes (FRAMES.md, The window)
N_BLE_MOST_DAY = 1      # ASSUMPTION: a unit played with, a window at its ceiling every day

# --- the relay, fed from the cells -------------------------------------------------------------
R_COIL = 22.0           # ohm +-10 %, TE PE014F02, coil code F02 (TE/Schrack PE bistable, Rev. 0717)
V_COIL_RATED = 2.2      # V, rated (same sheet)
V_COIL_SET = 1.65       # V, set and reset voltage (same sheet)
T_PULSE_S = 0.020       # s, the shortest energization (same sheet)
T_COIL_REF_C = 23.0     # C, the ambient temperature the coil's figures are given at (same sheet)
ALPHA_CU = 0.00393      # 1/K, copper's temperature coefficient (IEC 60028)
R_DRV = 1.05            # ohm, DRV8210 high side + low side, the larger of its packages (SLVSFY8B)
I_DRV_SLEEP_UA = 0.055  # uA, DRV8210 in SOT563 (DRL) asleep, at most, VM 5 V, 27 C (SLVSFY8B, 7.5)
I_DRV_ON_MA = 3.6       # mA, DRV8210 driving, at most (same); the piezo has a DRV8210 of its own,
#                         on the rail
I_PIEZO_MA = 12.0       # mA, the piezo ringing, at most, given at 10 V p-p; it gets 6.6 V p-p
#                         (Same Sky CPT-1495CI-300 rev 1.03)
T_RING_DAY_S = 60.0     # s, ASSUMPTION: an alarm rung a minute a day at full volume
RING_LIGHT_PCT = 10     # %, the front light at most while the piezo sounds (port.h,
#                         PORT_RING_LIGHT)
I_GUARD_GATE_UA = 0.1   # uA, the polarity guard's gate, at most, VGS 12 V: its gate sees the
                        # cells' whole voltage (HONGJIACHENG HL2305, Rev 2.0)
N_PULSES_DAY = 6        # ASSUMPTION: switchings a day
N_PULSES_MOST = 200     # ASSUMPTION: the most switchings a day, 100 on and 100 off, a unit
                        # beside a heater

# --- the cells' reading: a divider switched on by two MOSFETs, read by the ADC ------------------
R_DIV = 20.0e3          # ohm, the divider, 10 k and 10 k
R_GATE = 100.0e3        # ohm, each MOSFET's gate resistor: the P-channel's to the cells, the
#                         N-channel's to ground
Q_GATE_P_NC = 10.0      # nC, Hongjiacheng HL3401A, the P-channel on the cells' plus, at -4.5 V,
#                         typical, read off its figure 6 (Rev 2.0); less at the cells' voltage
Q_GATE_N_NC = 7.0       # nC, AOS AO3400A, the N-channel at its gate, at 4.5 V, at most (Rev 3.1)
I_DIV_FET_OFF_UA = 1.0  # uA, each of the two off, at most, 25 C: HL3401A at VDS 24 V (Rev 2.0),
#                         AO3400A at 30 V (Rev 3.1); at the cells' voltage the sheets give nothing
N_SAMPLES = 256         # samples a reading, added up by the SAADC's oversampling (the port)
F_SAMPLES_HZ = 1e6 / 3.5  # samples a second: each acquired 3 us, as a source of 10 kOhm wants
#                         (8.18.8, table 56), and converted in 0.5 us (11.18.1)
I_ADC_UA = 1300.0       # uA, the SAADC at 2 Msps on the 32 MHz crystal: typical (11.2.1.8)
T_DIV_ON_S = 0.0015     # s, ASSUMPTION: the divider on for a reading: its settling, 0.9 ms of
#                         samples and the P-channel's turn-off through its 100 k
V_CUT = 1.8             # V, where a coil pulse is cut
C_OUT_WORST_UF = 13.6   # uF, the converter's output capacitor at 3.3 V at worst: 17.7 typical,
#                         less its tolerance and 15 % for the cold (PARTS.md)
V_DD_MIN = 1.7          # V, the processor's lowest supply (table 91)

# --- the clock through a change of cells: the rail's capacitors carry System OFF ---------------
N_RAIL_CAPS = 2         # the rail's capacitors of 100 uF (PARTS.md)
C_RAIL_LEAST_UF = 36.0  # uF, each at 3.3 V after DC bias, less 20 % of tolerance (PARTS.md)
C_RAIL_TYP_UF = 45.0    # uF, each, typical at 3.3 V after DC bias (same)
I_OFF_UA = 1.0          # uA, System OFF with GRTC on the 32 kHz crystal: typical, no maximum
#                         given (11.2.1.1); with it the display's and the front light's MOSFETs off

# --- the network: a Zigbee end device, only when the unit is joined to one ---------------------
T_POLL_S = 7.5          # s, ASSUMPTION: a wake to the parent every 7.5 s, under the 7.68 s a parent
#                         holds a message (Silicon Labs, Zigbee, End Devices and Polling)
T_POLL_AWAKE_S = 0.010  # s, ASSUMPTION: awake 10 ms a wake
I_POLL_MA = 3.3         # mA, ASSUMPTION: 802.15.4 receiving as Bluetooth LE at 1 Mbps does
#                         (11.2.1.6): Nordic gives no figure for 802.15.4
T_ALIVE_S = 3600.0      # s, ASSUMPTION: a unit that only reports, once an hour

# --- the network: a Bluetooth listener, only where the unit is set to one -----------------------
I_TX_ADV_MA = 5.0       # mA, the radio sending at 0 dBm on the 32 MHz crystal: typical (11.2.1.6)
T_ADV_EVENT_S = 0.002   # s, ASSUMPTION: the radio on 2 ms an advertising event: three channels,
#                         some 0.4 ms each for 31 bytes at 1 Mbps, and their starts
N_ADV = 3               # advertising events an advertisement: 250 ms at 100 ms (the firmware)
T_LISTENER_S = 60.0     # s, an advertisement a minute (the firmware)
N_LISTENER_DAY = 24     # ASSUMPTION: advertisements at once a day, the output or the set
#                         temperature changed
T_LISTENER_AWAKE_S = 0.004  # s, ASSUMPTION: the processor awake 2 ms to start an advertisement
#                             and 2 ms to stop it

# --- how long the cells last: the makers' typical figures at 21 C, read off their sheets' curves --
C_ALK_MAH = 2000.0      # mAh, an alkaline AA to 1.2 V at 10 mA (Energizer E91, EBC-1102Q, page 2,
#                         Constant Current Performance); the unit ends lower, at 1.05 V a cell
#                         under the relay's load, and to 0.8 V the cell gives some 3000 mAh
SELF_ALK = 0.03         # a year, of its capacity, stored at 20 C (Energizer, Alkaline Manganese
#                         Dioxide Handbook and Application Manual, 2018, Shelf Life)
LI_STEPS = ((2000.0, 3.4), (1000.0, 3.1), (400.0, 2.9))  # mAh, and V of the pair meanwhile: a
#                         lithium AA at 1 mA holds some 1.7 V for 2000 mAh, falls from 1.58 to
#                         1.5 V over the next 1000 and to 1.4 V over 400 more, then steeply; to
#                         0.8 V it gives some 3500 mAh (Energizer L91, L91GL0618, page 1)
SELF_LI = 0.0025        # a year: some 95 % kept after 20 years stored (Energizer, Lithium Iron
#                         Disulfide Handbook and Application Manual, form 12004-A, Shelf Life)

# --- the peak: the coil, the radio sending and the front light, each apart from the others --------
I_TX_MAX_MA = 10.9       # mA, the radio sending at +8 dBm on the 32 MHz crystal, the most Nordic
#                          gives a figure for: typical, no maximum given (11.2.1.6)
I_CONV_LIM_MA = 100.0    # mA, the converter's average input current limit, set by CFG1 and CFG2;
#                          typical alone, no tolerance given (SLVSET3D 6.5, 7.3.4, table 7-2)
V_CONV_STOP = 1.62       # V, the lowest input it runs at: it stops 90-110 mV below its start,
#                          1.73-1.77 V (SLVSET3D 6.5)
V_CONV_STOP_MAX = 1.68   # V, the highest input it may stop at (same)
T_COLD_C = -20.0         # C, the coldest the unit works at (REQUIREMENTS)
T_HOT_C = 40.0           # C, the warmest

YEAR_S = 365.0 * 24 * 3600


def mah_year(avg_ua):
    return avg_ua * YEAR_S / 3600.0 / 1000.0


def from_cells(rail_ua, v_bat):
    """The cells' current for a load on the rail, through the converter."""
    return rail_ua * V_RAIL / (ETA * v_bat)


def main():
    rail = []

    # asleep
    rail.append(("asleep: System ON with GRTC on the crystal, all the RAM kept, typical",
                 I_SLEEP_UA))
    rail.append(("the watchdog, running through the sleep, typical", I_WDT_UA))

    # the readings
    rail.append(("a reading every 10 s, awake 2 ms", I_RUN_MA * 1000 * T_AWAKE_S / T_WAKE_S))
    sht_ua = (I_SHT_UP_UA * T_SHT_UP_S + I_SHT_MEAS_UA * T_SHT_MEAS_S) / T_WAKE_S
    rail.append(("the sensor, powered from a pin for one measurement, at most", sht_ua))
    rail.append(("the sensor's decoupling capacitor, charged at each reading",
                 C_SHT_NF * 1e-3 * V_RAIL / T_WAKE_S))

    # the display and the phone window
    lcd_ua = I_LCD_STB_UA + (I_LCD_OPR_UA - I_LCD_STB_UA) * 1.0 / T_REWRITE_S
    rail.append((f"the display, a whole rewrite every {T_REWRITE_S:g} s", lcd_ua))
    rail.append(("the display's switch held on: the 1.5 MΩ from its gate to the rail",
                 V_RAIL / R_LCD_GATE * 1e6))
    light_ua = I_LIGHT_MA * 1000 * T_LIGHT_S * N_PRESS_DAY / 86400
    rail.append((f"the front light, if fitted, {I_LIGHT_MA:.1f} mA at most, "
                 f"{N_PRESS_DAY} presses a day", light_ua))
    rail.append(("the front light's MOSFET off, at most", I_FET_OFF_UA))
    # the sensors' pin held on while the light is on; the SHT45 taken at its most measuring
    pin_ua = (I_OPT_UA + I_SHT_MEAS_UA) * (T_OPT_S + T_LIGHT_S) * N_PRESS_DAY / 86400
    rail.append(("the light sensor, its pin on through the light, at most", pin_ua))
    rail.append(("the piezo's bridge asleep, at most", I_DRV_SLEEP_UA))
    ble_ua = I_BLE_MA * 1000 * T_BLE_S * N_BLE_YEAR / YEAR_S
    rail.append((f"the phone window, {N_BLE_YEAR} a year", ble_ua))
    # the cells read at each reading and watched through each pulse: the ADC and the N-channel's
    # gate on the rail, the divider and the P-channel's gate on the cells
    t_adc_s = N_SAMPLES / F_SAMPLES_HZ
    read_rail_uc = (I_ADC_UA * t_adc_s + V_RAIL / R_GATE * 1e6 * T_DIV_ON_S
                    + Q_GATE_N_NC * 1e-3)
    watch_rail_uc = (I_ADC_UA + V_RAIL / R_GATE * 1e6) * T_PULSE_S + Q_GATE_N_NC * 1e-3
    rail.append(("the cells read every 10 s and watched through each pulse: the ADC, the "
                 "N-channel MOSFET's gate",
                 read_rail_uc / T_WAKE_S + watch_rail_uc * N_PULSES_DAY / 86400))

    rail_ua = sum(r[1] for r in rail)

    # straight from the cells
    i_coil_ma = V_COIL_RATED / R_COIL * 1000
    direct = [
        ("the converter's own quiescent current, at most", I_Q_UA),
        (f"the relay's coil, {N_PULSES_DAY} pulses a day",
         i_coil_ma * 1000 * T_PULSE_S * N_PULSES_DAY / 86400),
        ("the bridge asleep, at most", I_DRV_SLEEP_UA),
        ("the polarity guard's gate, at most", I_GUARD_GATE_UA),
        ("the bridge driving the pulses, at most",
         I_DRV_ON_MA * 1000 * T_PULSE_S * N_PULSES_DAY / 86400),
    ]
    div_cells_ua = (V_BAT_MAX / R_DIV + V_BAT_MAX / R_GATE) * 1e6
    read_cells_uc = div_cells_ua * T_DIV_ON_S + Q_GATE_P_NC * 1e-3
    watch_cells_uc = div_cells_ua * T_PULSE_S + Q_GATE_P_NC * 1e-3
    direct.append(("the same: the divider and the P-channel MOSFET's gate, at "
                   f"{V_BAT_MAX} V",
                   read_cells_uc / T_WAKE_S + watch_cells_uc * N_PULSES_DAY / 86400))
    direct.append(("the cells' divider off: its two MOSFETs, at most", 2 * I_DIV_FET_OFF_UA))
    direct_ua = sum(d[1] for d in direct)

    volts = (V_BAT_MID, V_BAT_END)
    total = [from_cells(rail_ua, v) + direct_ua for v in volts]

    # on a Zigbee network
    poll_rail_ua = I_POLL_MA * 1000 * T_POLL_AWAKE_S / T_POLL_S
    poll = [from_cells(poll_rail_ua, v) for v in volts]
    net = [t + p for t, p in zip(total, poll)]
    alive_rail_ua = I_POLL_MA * 1000 * T_POLL_AWAKE_S / T_ALIVE_S
    # with a Bluetooth listener
    adv_uc = I_TX_ADV_MA * 1000 * T_ADV_EVENT_S
    listen_uc = N_ADV * adv_uc + I_RUN_MA * 1000 * T_LISTENER_AWAKE_S
    listen_rail_ua = listen_uc / T_LISTENER_S + listen_uc * N_LISTENER_DAY / 86400
    listen = [from_cells(listen_rail_ua, v) for v in volts]
    heard = [t + p for t, p in zip(total, listen)]

    # switching most: each pulse more takes the coil, the bridge and the cells' watch
    n_more = N_PULSES_MOST - N_PULSES_DAY
    more_rail_ua = watch_rail_uc * n_more / 86400
    more_direct_ua = ((i_coil_ma + I_DRV_ON_MA) * 1000 * T_PULSE_S + watch_cells_uc) \
        * n_more / 86400
    most = [t + from_cells(more_rail_ua, v) + more_direct_ua for t, v in zip(total, volts)]
    most_net = [m + p for m, p in zip(most, poll)]

    # how long the cells last: alkaline cells at the current of the cells half spent; lithium
    # cells step by step at the voltage they hold, where the converter draws less
    c_li = sum(q for q, _ in LI_STEPS)

    def years(mid_ua, rail, direct_now):
        alk = C_ALK_MAH / (mah_year(mid_ua) + SELF_ALK * C_ALK_MAH)
        li = sum(q / (mah_year(from_cells(rail, v) + direct_now) + SELF_LI * c_li)
                 for q, v in LI_STEPS)
        return alk, li

    lasts = [
        ("on no network", years(total[0], rail_ua, direct_ua)),
        ("with a Bluetooth listener", years(heard[0], rail_ua + listen_rail_ua, direct_ua)),
        ("on a Zigbee network", years(net[0], rail_ua + poll_rail_ua, direct_ua)),
        (f"on a Zigbee network, {N_PULSES_MOST} pulses a day",
         years(most_net[0], rail_ua + poll_rail_ua + more_rail_ua, direct_ua + more_direct_ua)),
    ]

    # the peaks, kept apart: the radio sending, the front light on, the coil pulsed cold with the
    # processor awake; the cells see the largest. The alarm ringing is not kept apart from the
    # radio; while it rings the light gives RING_LIGHT_PCT at most.
    others_ma = (I_SHT_MEAS_UA + I_LCD_OPR_UA + I_OPT_UA) / 1000
    ring_ma = I_PIEZO_MA + I_DRV_ON_MA
    ring_light_ma = I_LIGHT_MA * RING_LIGHT_PCT / 100
    radio_rail_ma = I_RUN_MA + I_TX_MAX_MA + others_ma
    light_rail_ma = I_RUN_MA + others_ma + I_LIGHT_MA
    ring_rail_ma = I_RUN_MA + others_ma + ring_ma + ring_light_ma
    conv_rail_ma = max(radio_rail_ma, light_rail_ma, ring_rail_ma)
    peak_conv_ma = from_cells(conv_rail_ma, V_BAT_END)
    conv_stop_ma = from_cells(conv_rail_ma, V_CONV_STOP)
    all_rail_ma = radio_rail_ma + max(I_LIGHT_MA, ring_ma + ring_light_ma)
    k_cold = 1 + ALPHA_CU * (T_COLD_C - T_COIL_REF_C)
    r_coil_cold_low = R_COIL * 0.9 * k_cold
    # the coil draws most where the PWM just drives it through the whole pulse: above, the PWM
    # keeps the same average; below, the cells give less
    v_full = V_COIL_RATED * (R_COIL + R_DRV) / R_COIL
    i_coil_cold_ma = v_full / (r_coil_cold_low + R_DRV) * 1000
    peak_coil_ma = (i_coil_cold_ma + I_DRV_ON_MA
                    + from_cells(I_RUN_MA + others_ma, v_full))
    peak_ma = max(peak_conv_ma, peak_coil_ma)
    peak_both_ma = from_cells(all_rail_ma, v_full) + i_coil_cold_ma + I_DRV_ON_MA

    # the coil at the cells' end, the coil's resistance at its lowest
    r_low = R_COIL * 0.9
    v_coil_end = V_BAT_END * r_low / (r_low + R_DRV)
    margin_end = v_coil_end / V_COIL_SET - 1
    # the same when warm: the copper's resistance and so the set voltage rise together
    k_hot = 1 + ALPHA_CU * (T_HOT_C - T_COIL_REF_C)
    r_low_hot = r_low * k_hot
    v_coil_end_hot = V_BAT_END * r_low_hot / (r_low_hot + R_DRV)
    v_set_hot = V_COIL_SET * k_hot
    margin_hot = v_coil_end_hot / v_set_hot - 1
    # the PWM's duty that keeps the coil's average at its rated voltage with fresh cells
    v_coil_full = V_BAT_MAX * R_COIL / (R_COIL + R_DRV)
    duty_full = V_COIL_RATED / v_coil_full
    i_coil_cold_rated_ma = V_COIL_RATED / (R_COIL * k_cold) * 1000

    # one reading of the cells, and what holds the rail when a pulse stops the converter
    read_nc = (read_rail_uc + read_cells_uc) * 1000
    c_hold_uf = C_OUT_WORST_UF + N_RAIL_CAPS * C_RAIL_LEAST_UF
    hold_ms = c_hold_uf * (V_RAIL - V_DD_MIN) / (I_RUN_MA + others_ma)

    out = []
    out.append("# NIC-Agni — the sums")
    out.append("")
    out.append("Written by `calc/budget.py`; do not edit by hand. The sources and the assumptions")
    out.append("are named in the script. The maxima are those at 25 °C, the only ones the sheets")
    out.append("give for the display; Nordic gives the processor's and the radio's currents as")
    out.append("typical figures alone.")
    out.append("")
    out.append(f"## The {V_RAIL} V rail")
    out.append("")
    out.append("| what | average, µA |")
    out.append("|---|---|")
    for name, ua in rail:
        out.append(f"| {name} | {ua:.3f} |")
    out.append(f"| **the rail** | **{rail_ua:.2f}** |")
    out.append("")
    out.append("## From the cells")
    out.append("")
    out.append(f"| what | at {V_BAT_MID} V, µA | at {V_BAT_END} V, µA |")
    out.append("|---|---|---|")
    out.append(f"| the rail through the converter, efficiency {ETA * 100:.0f} % | "
               f"{from_cells(rail_ua, V_BAT_MID):.2f} | {from_cells(rail_ua, V_BAT_END):.2f} |")
    for name, ua in direct:
        out.append(f"| {name} | {ua:.3f} | {ua:.3f} |")
    out.append(f"| **total** | **{total[0]:.1f}** | **{total[1]:.1f}** |")
    out.append(f"| over a year, mAh | {mah_year(total[0]):.0f} | {mah_year(total[1]):.0f} |")
    out.append("")
    out.append("## On a Zigbee network")
    out.append("")
    out.append(f"| what | at {V_BAT_MID} V, µA | at {V_BAT_END} V, µA |")
    out.append("|---|---|---|")
    out.append(f"| a wake to the parent every {T_POLL_S:g} s, awake "
               f"{T_POLL_AWAKE_S * 1000:.0f} ms, {poll_rail_ua:.2f} µA on the rail | "
               f"{poll[0]:.2f} | {poll[1]:.2f} |")
    out.append(f"| **total, with the above** | **{net[0]:.1f}** | **{net[1]:.1f}** |")
    out.append(f"| over a year, mAh | {mah_year(net[0]):.0f} | {mah_year(net[1]):.0f} |")
    out.append(f"| a unit that only reports: a wake every {T_ALIVE_S / 60:.0f} min instead | "
               f"{from_cells(alive_rail_ua, V_BAT_MID):.3f} | "
               f"{from_cells(alive_rail_ua, V_BAT_END):.3f} |")
    out.append("")
    out.append("## With a Bluetooth listener")
    out.append("")
    out.append(f"| what | at {V_BAT_MID} V, µA | at {V_BAT_END} V, µA |")
    out.append("|---|---|---|")
    out.append(f"| an advertisement every {T_LISTENER_S:g} s and {N_LISTENER_DAY} a day at once, "
               f"each {N_ADV} advertising events of {adv_uc:.1f} µC and the processor awake "
               f"{T_LISTENER_AWAKE_S * 1000:.0f} ms, {listen_rail_ua:.2f} µA on the rail | "
               f"{listen[0]:.2f} | {listen[1]:.2f} |")
    out.append(f"| **total, with the above** | **{heard[0]:.1f}** | **{heard[1]:.1f}** |")
    out.append(f"| over a year, mAh | {mah_year(heard[0]):.0f} | {mah_year(heard[1]):.0f} |")
    out.append("")
    out.append("## How long the cells last")
    out.append("")
    out.append(f"Two alkaline cells of {C_ALK_MAH:.0f} mAh, less {SELF_ALK * 100:g} % a year, "
               f"at the current at {V_BAT_MID} V;")
    out.append(f"two lithium cells of {c_li:.0f} mAh, less {SELF_LI * 100:g} % a year, at the "
               "voltage they hold. The makers'")
    out.append("typical figures at 21 °C, read off their curves; no least capacity is given.")
    out.append("")
    out.append("| the unit | alkaline, years | lithium, years |")
    out.append("|---|---|---|")
    for name, (alk, li) in lasts:
        out.append(f"| {name} | {alk:.1f} | {li:.1f} |")
    out.append("")
    out.append("## Switching most")
    out.append("")
    out.append(f"| what | at {V_BAT_MID} V, µA | at {V_BAT_END} V, µA |")
    out.append("|---|---|---|")
    out.append(f"| {N_PULSES_MOST} pulses a day instead of {N_PULSES_DAY}, a unit beside a "
               f"heater: the total | {most[0]:.1f} | {most[1]:.1f} |")
    out.append(f"| over a year, mAh | {mah_year(most[0]):.0f} | {mah_year(most[1]):.0f} |")
    out.append(f"| the same on a Zigbee network | {most_net[0]:.1f} | {most_net[1]:.1f} |")
    out.append(f"| over a year, mAh | {mah_year(most_net[0]):.0f} | "
               f"{mah_year(most_net[1]):.0f} |")
    out.append("")
    out.append("## The phone window at its most")
    out.append("")
    out.append(f"| what | at {V_BAT_MID} V, µA | at {V_BAT_END} V, µA |")
    out.append("|---|---|---|")
    most_ble_rail_ua = I_BLE_MA * 1000 * T_BLE_MOST_S * N_BLE_MOST_DAY / 86400 - ble_ua
    play = [t + from_cells(most_ble_rail_ua, v) for t, v in zip(total, volts)]
    out.append(f"| a unit played with: a window at its ceiling of {T_BLE_MOST_S / 60:.0f} min "
               f"every day instead of {N_BLE_YEAR} a year, the radio receiving throughout: the "
               f"total | {play[0]:.1f} | {play[1]:.1f} |")
    out.append(f"| over a year, mAh | {mah_year(play[0]):.0f} | {mah_year(play[1]):.0f} |")
    out.append("")
    out.append("## Switched on in the menu")
    out.append("")
    out.append(f"| what | at {V_BAT_MID} V, µA | at {V_BAT_END} V, µA |")
    out.append("|---|---|---|")
    blink_rail_ua = (I_LCD_OPR_UA - I_LCD_STB_UA) * 1.0 / T_BLINK_S
    out.append(f"| the display's blink, once in {T_BLINK_S:g} s, a whole rewrite more | "
               f"{from_cells(blink_rail_ua, V_BAT_MID):.2f} | "
               f"{from_cells(blink_rail_ua, V_BAT_END):.2f} |")
    ring_day_ua = ring_ma * 1000 * T_RING_DAY_S / 86400
    out.append(f"| an alarm rung {T_RING_DAY_S:g} s a day at full volume, the piezo and its "
               f"bridge at their most | {from_cells(ring_day_ua, V_BAT_MID):.2f} | "
               f"{from_cells(ring_day_ua, V_BAT_END):.2f} |")
    out.append("")
    out.append("## The peak")
    out.append("")
    out.append("| what | value |")
    out.append("|---|---|")
    out.append(f"| the rail: the processor running with the radio sending at +8 dBm, the sensor "
               f"and the display at their most | {radio_rail_ma:.1f} mA |")
    out.append(f"| the rail: the processor running with the front light, the sensor and the "
               f"display at their most | {light_rail_ma:.1f} mA |")
    out.append(f"| the rail: the processor running with the alarm ringing, the piezo and its "
               f"bridge, the light at {RING_LIGHT_PCT} %, the sensor and the display at their "
               f"most | {ring_rail_ma:.1f} mA |")
    out.append(f"| the converter's input from the cells, the larger, at {V_BAT_END} V | "
               f"{peak_conv_ma:.0f} mA |")
    out.append(f"| the same at {V_CONV_STOP} V, the lowest input the converter runs at | "
               f"{conv_stop_ma:.0f} mA |")
    out.append(f"| the converter's input limit, typical alone | {I_CONV_LIM_MA:.0f} mA |")
    out.append(f"| the radio and the light at once at {V_CONV_STOP} V | "
               f"{from_cells(radio_rail_ma + I_LIGHT_MA, V_CONV_STOP):.0f} mA |")
    out.append(f"| the radio and the alarm with the light at {RING_LIGHT_PCT} % at once at "
               f"{V_BAT_END} V | {from_cells(ring_rail_ma + I_TX_MAX_MA, V_BAT_END):.0f} mA |")
    out.append(f"| the same at {V_CONV_STOP} V | "
               f"{from_cells(ring_rail_ma + I_TX_MAX_MA, V_CONV_STOP):.0f} mA |")
    out.append(f"| the coil's current at −{abs(T_COLD_C):.0f} °C, coil −10 %, at most, from "
               f"{v_full:.1f} V up | {i_coil_cold_ma:.0f} mA |")
    out.append(f"| that pulse, the bridge and the processor awake, from the cells at "
               f"{v_full:.1f} V | {peak_coil_ma:.0f} mA |")
    out.append(f"| the peak, the coil, the radio and the light kept apart | "
               f"{peak_ma:.0f} mA |")
    out.append(f"| all at once, were they not kept apart | {peak_both_ma:.0f} mA |")
    out.append("")
    out.append("## The cells' reading")
    out.append("")
    out.append("| what | value |")
    out.append("|---|---|")
    out.append(f"| the divider on for a reading, {N_SAMPLES} samples at "
               f"{F_SAMPLES_HZ / 1e6:.2f} Msps | {T_DIV_ON_S * 1000:.1f} ms |")
    out.append(f"| a reading's charge at {V_BAT_MAX} V: the divider, the gates and their "
               f"resistors, the ADC | {read_nc:.0f} nC |")
    out.append(f"| the rail held by its capacitors alone at their least, {c_hold_uf:.0f} µF, "
               f"from {V_RAIL} to {V_DD_MIN} V, the processor awake | {hold_ms:.0f} ms |")
    out.append(f"| a coil pulse, the shortest | {T_PULSE_S * 1000:.0f} ms |")
    out.append(f"| a pulse cut at {V_CUT} V, above the converter's highest stop, "
               f"{V_CONV_STOP_MAX} V | {(V_CUT - V_CONV_STOP_MAX) * 1000:.0f} mV over it |")
    out.append("")
    out.append("## The clock through a change of cells")
    out.append("")
    out.append("| what | value |")
    out.append("|---|---|")
    off_ua = I_OFF_UA + 2 * I_FET_OFF_UA
    for c_uf, how in ((C_RAIL_LEAST_UF, "at their least"), (C_RAIL_TYP_UF, "typical")):
        hold_s = N_RAIL_CAPS * c_uf * (V_RAIL - V_DD_MIN) / off_ua
        out.append(f"| System OFF held by the rail's {N_RAIL_CAPS} capacitors, {c_uf:g} µF each "
                   f"{how}, from {V_RAIL} to {V_DD_MIN} V at {off_ua:g} µA | {hold_s:.0f} s |")
    out.append("")
    out.append("## The relay's coil")
    out.append("")
    out.append("| what | value |")
    out.append("|---|---|")
    out.append(f"| the coil's current at its rated {V_COIL_RATED} V, {T_COIL_REF_C:.0f} °C | "
               f"{i_coil_ma:.0f} mA |")
    out.append(f"| the same at −{abs(T_COLD_C):.0f} °C | {i_coil_cold_rated_ma:.0f} mA |")
    out.append(f"| the coil's voltage at the cells' end, {V_BAT_END} V, coil −10 %, "
               f"bridge {R_DRV} Ω | {v_coil_end:.2f} V |")
    out.append(f"| its margin over the set voltage, {V_COIL_SET} V | {margin_end * 100:.0f} % |")
    out.append(f"| at {T_HOT_C:.0f} °C: the coil's voltage, the set voltage | "
               f"{v_coil_end_hot:.2f} V, {v_set_hot:.2f} V |")
    out.append(f"| its margin then | {margin_hot * 100:.0f} % |")
    out.append(f"| the coil's voltage with fresh cells, {V_BAT_MAX} V | {v_coil_full:.2f} V |")
    out.append(f"| the PWM's duty for a {V_COIL_RATED} V average then | "
               f"{duty_full * 100:.0f} % |")
    out.append("")
    os.makedirs(os.path.join("calc", "out"), exist_ok=True)
    with open(os.path.join("calc", "out", "numbers.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(out))
    print("\n".join(out))


if __name__ == "__main__":
    main()
