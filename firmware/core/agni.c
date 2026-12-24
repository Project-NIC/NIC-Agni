#include "agni.h"

#include <string.h>

#include "alarms.h"
#include "boot.h"
#include "cells.h"
#include "clock.h"
#include "dcf77.h"
#include "events.h"
#include "frames.h"
#include "net.h"
#include "programs.h"
#include "regulate.h"
#include "settings.h"
#include "ui.h"
#include "../port/port.h"

static uint8_t settings[SETTINGS_SIZE];
static uint8_t key[32], salt[16];  /* the password's key and salt; zero where none is set */
static int16_t set_centi;     /* the set temperature, 0.01 C */
static int16_t room_centi;
static uint16_t room_rh;
static uint32_t period = 0xFFFFFFFFu;  /* the key of the set temperature's period */
static bool room_ok;          /* the last reading came: else the fault E1 */
static bool room_any;         /* a reading came since the start */
static uint8_t room_fails;    /* the readings failed in a row */
static uint32_t raised_until; /* the raise's or the hold's end, by the unit's running s; 0 none */
static int16_t raised_from;   /* the set temperature before it */
static uint8_t found;         /* what the port found, kept with the settings */
static bool was_weak;

/* Cells empty or bad: the relay reset first; once it is, one last report, the screen to the
 * display's part, and sleep until the cover is opened (PRINCIPLE.md, The cells). */
static void spent(bool report)
{
    regulate_spent(port_clock());
    if (!cells_spent())
        return;
    if (report)
        net_last();
    alarms_stop();
    dcf77_stop();
    ui_sleep();
    boot_off(BOOTLOG_END_CELL);
    port_sleep_lid();
}

/* The room from the sensor, with its offset; a failed reading leaves the last one and shows E1.
 * Three failed in a row, half a minute, or none since the start: the output off until a reading
 * comes, as common thermostats stop on a sensor's fault (PRINCIPLE.md, The sensor). */
#define ROOM_FAILS 3u

static void read_room(void)
{
    int16_t centi;
    uint16_t rh;
    room_ok = port_sht45(&centi, &rh);
    if (room_ok) {
        room_centi = (int16_t)(centi + (int8_t)settings[S_OFFSET] * 10);
        room_rh = rh;
        room_any = true;
        room_fails = 0;
    } else if (room_fails < ROOM_FAILS)
        room_fails++;
    cells_room(room_centi);
}

static bool room_read(void) { return room_any && room_fails < ROOM_FAILS; }

static void off(void);

/* The start, its steps in the boot log: the settings absent where none are kept, wrong where
 * their check fails; the sensor an error, EIO, where its reading fails. */
#define BOOT_EIO 5u

static void start(void)
{
    events_start();
    clock_start();
    const bool kept = settings_from_flash(settings, key, salt, &found);
    const bool wrong = kept && settings_check(settings) >= 0;
    if (!kept || wrong)
        settings_defaults(settings);
    boot_step(BOOT_SETTINGS, !kept ? BOOTLOG_ABSENT : wrong ? BOOTLOG_WRONG : BOOTLOG_GOOD, 0);
    net_start();
    set_centi = (int16_t)(settings[S_MOON] * 50);  /* none since the start: the moon */
    period = 0xFFFFFFFFu;
    room_any = false;
    room_fails = 0;
    read_room();  /* before the cells' test, whose values keep the room's temperature */
    boot_step(BOOT_SENSOR, room_ok ? BOOTLOG_GOOD : BOOTLOG_ERROR, room_ok ? 0 : BOOT_EIO);
    const bool back = cells_start(port_clock());
    boot_step(BOOT_CELLS, BOOTLOG_GOOD, 0);
    regulate_start(port_clock());
    regulate_off_back(events_output_off());
    alarms_start();
    dcf77_start();
    ui_start();
    boot_step(BOOT_DISPLAY, BOOTLOG_GOOD, 0);
    frames_cable(port_cable());
    if (port_lid())
        off();  /* a start with the front off, which a port makes with the USB cable in alone */
    else
        spent(!back);
}

/* The front off: the cells' states free, the relay reset, the display off and the port asleep; the
 * reset's pulse cut, it stays awake and tries again at the next tick. */
static void off(void)
{
    cells_lid(true, port_clock());
    const bool reset = regulate_lid(port_clock());
    alarms_stop();
    dcf77_stop();
    ui_sleep();
    if (!reset)
        return;
    boot_off(BOOTLOG_END_SWITCH);
    port_sleep_lid();
}

/* The cover off: as above, the unit asleep with its clock, so that the rail's capacitors carry it
 * through a change of cells; back on: the cells' test again (PRINCIPLE.md, The supply). */
static void lid(void)
{
    if (port_lid()) {
        events_add(EVENT_LID);
        if (!cells_spent())
            net_keep();  /* Z's copy before the cells come out */
        off();
    } else {
        read_room();
        cells_lid(false, port_clock());
        regulate_start(port_clock());
        alarms_start();  /* the port's alarm was taken back for the sleep */
        if (cells_spent())
            spent(true);
        else
            ui_start();
    }
}

/* The USB cable in: the phone's window on it and the cells not judged; out: the window ends and the
 * cells' test again where the cover is on, which may find them spent (PRINCIPLE.md, The supply). */
static void cable(void)
{
    const bool in = port_cable();
    cells_cable(in, port_clock());
    frames_cable(in);
    if (!in)
        spent(true);
}

/* What the set temperature follows now, and the key of its period: a new key, a new mode or
 * program or a change of the program, sets it; until then the arrows and the gateway change it. */
static int16_t follow(uint32_t *key)
{
    const int16_t sun = (int16_t)(settings[S_SUN] * 50), moon = (int16_t)(settings[S_MOON] * 50);
    uint8_t weekday;
    uint16_t minute;

    switch (settings[S_MODE]) {
    case MODE_SUN: *key = 0xF0000000u | MODE_SUN; return sun;
    case MODE_MOON: *key = 0xF0000000u | MODE_MOON; return moon;
    case MODE_SNOWFLAKE: *key = 0xF0000000u | MODE_SNOWFLAKE;
        return (int16_t)(settings[S_SNOW] * 50);
    case MODE_HOLIDAY: *key = 0xF0000000u | MODE_HOLIDAY;
        return (int16_t)(settings[S_HOLIDAY_TEMP] * 50);
    default: break;
    }
    if (!clock_known()) {  /* the moon until the clock is set and confirmed */
        *key = 0xF0000000u | 0x10u;
        return moon;
    }
    clock_local(port_clock(), (int8_t)settings[S_ZONE], settings[S_SUMMER], &weekday, &minute);
    const program_now_t now = programs_now(settings, net_z(), net_z_runs(), weekday, minute);
    *key = (uint32_t)settings[S_PROGRAM] << 16 | now.since;
    return now.centi;
}

/* The day today, of the local calendar: its year from 2000, its month and its day in one. */
static uint32_t today(void)
{
    uint16_t y;
    uint8_t m, d;
    clock_date(clock_local_s(port_clock(), (int8_t)settings[S_ZONE], settings[S_SUMMER]), &y, &m,
               &d);
    return (uint32_t)(y - 2000u) << 16 | (uint32_t)m << 8 | d;
}

/* The holiday over: the program again from the start of the day kept as its end. A lost clock
 * ends none: the holiday's temperature holds until the clock is set. */
static void holiday_over(void)
{
    static uint8_t s[SETTINGS_SIZE];
    if (settings[S_MODE] != MODE_HOLIDAY || !clock_known()
        || today() < ((uint32_t)settings[S_HOLIDAY_YEAR] << 16
                      | (uint32_t)settings[S_HOLIDAY_MONTH] << 8 | settings[S_HOLIDAY_DAY]))
        return;
    memcpy(s, settings, SETTINGS_SIZE);
    s[S_MODE] = MODE_PROGRAM;
    agni_settings_write(s);
}

/* The raise or the hold over or taken back: the set temperature as it was before, and the
 * program's wherever the program changed meanwhile. */
static void raise_end(void)
{
    if (raised_until) {
        raised_until = 0;
        set_centi = raised_from;
    }
}

static void tick(void)
{
    uint32_t key;

    if (port_lid()) {  /* the front off, the relay's reset cut */
        off();
        return;
    }
    holiday_over();
    const int16_t target = follow(&key);
    if (cells_spent())
        return;
    read_room();
    cells_tick();
    if (!agni_raised())
        raise_end();
    if (key != period && !agni_raised()) {  /* held: the program changes nothing */
        period = key;
        if (target != SET_HOLD)
            set_centi = target;
    }
    /* cooling is the heating turned over: the room's and the set temperature with their signs
     * turned, so the open window is found by a fast rise; every off stays the relay reset */
    const int16_t sign = settings[S_OUTPUT] == OUTPUT_COOLING ? -1 : 1;
    /* the output off by hand still heats below the snowflake's temperature, as *When off* is set */
    const int16_t frost = settings[S_OUTPUT] == OUTPUT_HEATING && settings[S_WHEN_OFF]
                        ? (int16_t)(settings[S_SNOW] * 50) : NO_FROST;
    regulate_tick((int16_t)(sign * room_centi), (int16_t)(sign * agni_set()), frost,
                  settings[S_HYST], settings[S_OUTPUT] != OUTPUT_THERMOMETER && room_read(),
                  settings[S_WINDOW] != 0, port_clock());
    regulate_test(port_clock());
    spent(true);
    if (cells_spent())
        return;  /* the last report was the cells' */
    const bool weak = cells_state() == CELLS_WEAK;
    if (weak && !was_weak)
        net_keep();  /* Z's copy while the cells still erase a page safely */
    was_weak = weak;
    alarms_tick();
    dcf77_tick();
    net_tick();
    frames_tick();
    ui_tick();
}

/* The highest the buttons may set: 30 C, or the highest limit where they are not free. */
static int16_t ceiling(void)
{
    return (int16_t)(settings[S_RIGHTS] == RIGHTS_FREE ? 3000 : settings[S_HIGHEST] * 50);
}

/* The raise's hours, of the unit's running: a clock set meanwhile neither cuts nor stretches
 * them. */
bool agni_raised(void) { return raised_until && clock_run_s() < raised_until; }

int16_t agni_set(void) { return set_centi; }

bool agni_room(int16_t *centi)
{
    *centi = room_centi;
    return room_ok;
}

uint16_t agni_rh_centi(void) { return room_rh; }

void agni_set_by_gateway(int16_t centi) { set_centi = centi; }

bool agni_humidity(uint8_t *percent)
{
    const unsigned p = (room_rh + 50u) / 100u;
    *percent = (uint8_t)(p > 100 ? 100 : p);
    return room_ok;
}

void agni_step(int dir)
{
    const int16_t lo = (int16_t)(settings[S_RIGHTS] == RIGHTS_LIMITS ? settings[S_LOWEST] * 50
                                                                     : 500);
    const int16_t hi = ceiling(), v = (int16_t)((set_centi + 25) / 50 * 50 + dir * 50);
    set_centi = v < lo ? lo : v > hi ? hi : v;
}

/* The set temperature higher by an amount, up to the ceiling, and held for the set hours whatever
 * the program changes meanwhile; one running takes no other and grows no longer. */
static void hold(int16_t by)
{
    if (agni_raised())
        return;
    const int16_t up = (int16_t)(set_centi + by), top = ceiling();
    raised_from = set_centi;
    set_centi = up <= top ? up : set_centi > top ? set_centi : top;
    raised_until = clock_run_s() + settings[S_RAISE_HOURS] * 3600u;
}

void agni_raise(void)
{
    events_add(EVENT_FUNCTION_BUTTON);
    hold((int16_t)(settings[S_RAISE] * 50));
}

void agni_hold(bool on)
{
    if (on)
        hold(0);
    else
        raise_end();
}

bool agni_holiday(uint8_t days, uint8_t temp)
{
    static uint8_t s[SETTINGS_SIZE];
    uint16_t y;
    uint8_t m, d;

    if (!clock_known())
        return false;
    const uint32_t l = clock_local_s(port_clock(), (int8_t)settings[S_ZONE], settings[S_SUMMER]);
    clock_date((l / 86400u + days) * 86400u, &y, &m, &d);
    memcpy(s, settings, SETTINGS_SIZE);
    s[S_HOLIDAY_DAYS] = days;
    s[S_HOLIDAY_TEMP] = temp;
    s[S_HOLIDAY_YEAR] = (uint8_t)(y - 2000u);
    s[S_HOLIDAY_MONTH] = m;
    s[S_HOLIDAY_DAY] = d;
    s[S_MODE] = MODE_HOLIDAY;
    return agni_settings_write(s);
}

const program_t *agni_gateway(void) { return net_z(); }
const uint8_t *agni_settings(void) { return settings; }
const uint8_t *agni_key(void) { return key; }
const uint8_t *agni_salt(void) { return salt; }

bool agni_settings_write(const uint8_t *given)
{
    static uint8_t s[SETTINGS_SIZE];  /* too large for the stack */
    const bool network = given[S_NETWORK] != settings[S_NETWORK];
    memcpy(s, given, SETTINGS_SIZE);
    if (settings_check(s) >= 0)
        return false;
    if (s[S_NETWORK] == NETWORK_THREAD && !(port_fitted() & FITTED_THREAD))
        return false;  /* Thread where the port carries it */
    /* the gateway's program is Z, and T on Thread: with the network it goes over to the other,
     * and the other network's is refused */
    const uint8_t gw = s[S_NETWORK] == NETWORK_THREAD ? RUNS_T : RUNS_Z;
    if (network && s[S_PROGRAM] != RUNS_WEEK)
        s[S_PROGRAM] = gw;
    if (s[S_PROGRAM] != RUNS_WEEK && s[S_PROGRAM] != gw)
        return false;
    if (!memcmp(s, settings, SETTINGS_SIZE))
        return true;   /* nothing changes: no copy written */
    if (s[S_RIGHTS] != settings[S_RIGHTS])
        events_add_value(EVENT_RIGHTS, s[S_RIGHTS]);
    /* a new mode, program or temperature sets the set temperature and ends a raise; the rest
     * leaves them */
    if (s[S_MODE] != settings[S_MODE] || s[S_PROGRAM] != settings[S_PROGRAM]
        || memcmp(&s[S_SUN], &settings[S_SUN], 3) || memcmp(&s[S_WEEK], &settings[S_WEEK], 7)
        || s[S_HOLIDAY_TEMP] != settings[S_HOLIDAY_TEMP]
        || memcmp(&s[S_P5], &settings[S_P5], 4 * OWN_BYTES)) {
        raise_end();
        period = 0xFFFFFFFFu;
    }
    memcpy(settings, s, SETTINGS_SIZE);
    settings_to_flash(settings, key, salt, found);
    if (network)
        net_leave();   /* off the old network; Z and T share one store, which it empties */
    return true;
}

uint8_t agni_found(void) { return found; }

void agni_find(uint8_t f)
{
    if (f == found)
        return;
    found = f;
    settings_to_flash(settings, key, salt, found);
}

void agni_password(const uint8_t new_key[32], const uint8_t new_salt[16])
{
    memcpy(key, new_key, sizeof key);
    memcpy(salt, new_salt, sizeof salt);
    settings_to_flash(settings, key, salt, found);
}

void agni_factory_reset(void)
{
    events_add(EVENT_RESET);
    settings_defaults(settings);
    memset(key, 0, sizeof key);
    memset(salt, 0, sizeof salt);
    settings_to_flash(settings, key, salt, found);
    net_leave();
    regulate_off_back(false);
    period = 0xFFFFFFFFu;
    raised_until = 0;
}

void agni_reset_asleep(void)
{
    events_start();
    if (!settings_from_flash(settings, key, salt, &found))
        found = 0;
    net_start();
    agni_factory_reset();
}

static void p16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

void agni_state(uint8_t out[AGNI_STATE_SIZE])
{
    static const uint8_t networks[] = {0, 2, 3, 5};  /* joined one less: Zigbee 1, Thread 4 */
    const uint32_t utc = clock_known() ? port_clock() + 946684800u : 0;  /* since 1970 */
    const uint8_t net = settings[S_NETWORK];

    p16(out, room_ok ? (uint16_t)room_centi : 0x8000u);  /* no reading: ZCL's invalid value */
    p16(out + 2, room_rh);
    p16(out + 4, (uint16_t)agni_set());
    out[6] = (uint8_t)(regulate_heating() | regulate_is_off() << 1 | agni_raised() << 2);
    out[7] = (uint8_t)cells_state();
    p16(out + 8, cells_rest_mv());
    p16(out + 10, (uint16_t)cells_headroom_mv());
    for (unsigned k = 0; k < 4; k++)
        out[12 + k] = (uint8_t)(utc >> 8 * k);
    const bool joined = (net == NETWORK_ZIGBEE || net == NETWORK_THREAD) && port_network_joined();
    out[16] = net < sizeof networks ? (uint8_t)(networks[net] - joined) : 0xFFu;
}

void agni_wake(agni_wake_t why)
{
    switch (why) {
    case AGNI_START: start(); break;
    case AGNI_TICK: tick(); break;
    case AGNI_BUTTON: ui_buttons(port_buttons()); break;
    case AGNI_LID: lid(); break;
    case AGNI_ALARM:
        if (!cells_spent())
            alarms_due();
        break;
    case AGNI_PHONE: break;    /* the port hands the frame to frames_received() */
    case AGNI_NETWORK: break;  /* the port calls net_write() and net_schedule() */
    case AGNI_CABLE: cable(); break;
    }
}
